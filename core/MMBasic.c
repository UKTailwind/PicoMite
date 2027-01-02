/*
 * @cond
 * The following section will be excluded from the documentation.
 */
/***********************************************************************************************************************
PicoMite MMBasic

MMBasic.c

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

#define MMBASIC_C_INTERNAL /* suppress static inline FloatToInt32/64 in MMBasic.h */
#include <stdio.h>
#include <limits.h>
#include <stdarg.h>
#include "MMBasic.h"
#include "pico/stdlib.h"
#include "Functions.h"
#include "Commands.h"
#include "Operators.h"
#include "Custom.h"
#include "Hardware_Includes.h"
#include "TTF.h"
#include "Turtle.h"
#include "hardware/flash.h"
#if !defined(PICOMITEWEB) || defined(PICOMITEPICOCALC) || defined(PICOMITEWEBUSB)
#include "pico/multicore.h"
#endif

// this is the command table that defines the various tokens for commands in the source code
// most of them are listed in the .h files so you should not add your own here but instead add
// them to the appropiate .h file
#define INCLUDE_COMMAND_TABLE
const struct s_tokentbl commandtbl[] = {
#include "Functions.h"
#include "Commands.h"
#include "Operators.h"
#include "Custom.h"
#include "Hardware_Includes.h"
};
#undef INCLUDE_COMMAND_TABLE

// this is the token table that defines the other tokens in the source code
// most of them are listed in the .h files so you should not add your own here
// but instead add them to the appropiate .h file
#define INCLUDE_TOKEN_TABLE
const struct s_tokentbl tokentbl[] = {
#include "Functions.h"
#include "Commands.h"
#include "Operators.h"
#include "Custom.h"
#include "Hardware_Includes.h"
};
#undef INCLUDE_TOKEN_TABLE
int maxlocalvars = MAXLOCALVARS;
int maxglobalvars = MAXGLOBALVARS;
// these are initialised at startup
int CommandTableSize, TokenTableSize;
#ifdef rp2350
// Character classification - single memory access vs function calls
__not_in_flash("data") const unsigned char name_start_tbl[256] = {
    ['A' ... 'Z'] = 1, ['a' ... 'z'] = 1, ['_'] = 1};

__not_in_flash("data") const unsigned char name_char_tbl[256] = {
    ['A' ... 'Z'] = 1, ['a' ... 'z'] = 1, ['0' ... '9'] = 1, ['_'] = 1, ['.'] = 1, [0x1e] = 1};

__not_in_flash("data") const unsigned char name_end_tbl[256] = {
    ['A' ... 'Z'] = 1, ['a' ... 'z'] = 1, ['0' ... '9'] = 1, ['_'] = 1, ['.'] = 1, ['$'] = 1, ['!'] = 1, ['%'] = 1};

/*__not_in_flash("data") const unsigned char charmap[256] = {
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f,
    0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18, 0x19, 0x1a, 0x1b, 0x1c, 0x1d, 0x1e, 0x1f,
    0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2a, 0x2b, 0x2c, 0x2d, 0x2e, 0x2f,
    0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3a, 0x3b, 0x3c, 0x3d, 0x3e, 0x3f,
    0x40, 0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4a, 0x4b, 0x4c, 0x4d, 0x4e, 0x4f,
    0x50, 0x51, 0x52, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5a, 0x5b, 0x5c, 0x5d, 0x5e, 0x5f,
    0x60, 0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4a, 0x4b, 0x4c, 0x4d, 0x4e, 0x4f,
    0x50, 0x51, 0x52, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5a, 0x7b, 0x7c, 0x7d, 0x7e, 0x7f,
    0x80, 0x81, 0x82, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88, 0x89, 0x8a, 0x8b, 0x8c, 0x8d, 0x8e, 0x8f,
    0x90, 0x91, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9a, 0x9b, 0x9c, 0x9d, 0x9e, 0x9f,
    0xa0, 0xa1, 0xa2, 0xa3, 0xa4, 0xa5, 0xa6, 0xa7, 0xa8, 0xa9, 0xaa, 0xab, 0xac, 0xad, 0xae, 0xaf,
    0xb0, 0xb1, 0xb2, 0xb3, 0xb4, 0xb5, 0xb6, 0xb7, 0xb8, 0xb9, 0xba, 0xbb, 0xbc, 0xbd, 0xbe, 0xbf,
    0xc0, 0xc1, 0xc2, 0xc3, 0xc4, 0xc5, 0xc6, 0xc7, 0xc8, 0xc9, 0xca, 0xcb, 0xcc, 0xcd, 0xce, 0xcf,
    0xd0, 0xd1, 0xd2, 0xd3, 0xd4, 0xd5, 0xd6, 0xd7, 0xd8, 0xd9, 0xda, 0xdb, 0xdc, 0xdd, 0xde, 0xdf,
    0xe0, 0xe1, 0xe2, 0xe3, 0xe4, 0xe5, 0xe6, 0xe7, 0xe8, 0xe9, 0xea, 0xeb, 0xec, 0xed, 0xee, 0xef,
    0xf0, 0xf1, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7, 0xf8, 0xf9, 0xfa, 0xfb, 0xfc, 0xfd, 0xfe, 0xff};
*/
#endif

// Forward declarations for struct helper functions (NOT in RAM for size savings)
#ifdef STRUCTENABLED
int ValidateStructParam(int varIndex, int argVarIndex, void *argval_s, int argtype, unsigned char *argname, int argStructIdx);
unsigned char *CopyStructReturn(void *struct_data, int struct_type_idx, int *out_struct_type);
void *ResolveStructMember(unsigned char *struct_ptr, int struct_idx, unsigned char *member_path,
                          unsigned char **pp, int *member_type);
int FindStructBase(unsigned char *basename, int baselen, int *pvindex);
#endif

struct s_vartbl *g_slotrec[MAXVARS];                                    // the record of each variable number (VREC)
struct s_varmem g_varmem;                                               // the globals' record chunks (MMBasic.h)
static struct s_vartbl g_emptyrec;                                      // every free global slot's record
static struct s_vartbl g_blockedrec = {.name = "~", .type = T_BLOCKED}; // every blocked one's (see erase)
int g_varcnt = 0;                                                       // number of variables
int g_VarIndex;                                                         // Global set by findvar after a variable has been created or found
int g_Localvarcnt;                                                      // number of LOCAL variables
int g_Globalvarcnt;                                                     // number of GLOBAL variables
int g_LocalIndex;                                                       // used to track the level of local variables
unsigned char OptionExplicit, OptionEscape, OptionConsole;              // used to force the declaration of variables before their use
/* OPTION ESCAPE and OPTION EXPLICIT off for one argument (a regular expression, an {expression} in a web page): a bit for
   each level (g_LocalIndex) with such an argument being evaluated, so that a FUNCTION in it runs with the option as the
   program set it. An error that is skipped takes its own level's bit and the deeper ones' away (error). */
uint64_t EscapeOff;
#ifdef PICOMITEWEB
uint64_t ExplicitOff;
#endif
static bool __attribute__((noinline)) OffHere(const uint64_t *off) // (in flash: asked only while the option is on)
{
    return (*off & LEVELBIT) != 0;
}
bool OptionNoCheck = false;
unsigned char DefaultType; // the default type if a variable is not specifically typed
int emptyarray = 0;
int g_FunReturnArrayCount = 0;    // >0 means DefinedSubFun just returned a whole array (element count); consumed by cmd_let's array assignment, an error anywhere else
int TempStringClearStart;         // used to prevent clearing of space in an expression that called a FUNCTION
unsigned char *subfun[MAXSUBFUN]; // table used to locate all subroutines and functions
jmp_buf jmprun;
jmp_buf mark;                     // longjump to recover from an error and abort
jmp_buf ErrNext;                  // longjump to recover from an error and continue
unsigned char inpbuf[STRINGSIZE]; // used to store user keystrokes until we have a line
unsigned char tknbuf[STRINGSIZE]; // used to store the tokenised representation of the users input line

// ---------------------------------------------------------------------------
// Performance instrumentation counters.
//
// All large counter arrays are heap-allocated only when OPTION PROFILING ON
// is in effect; the pointer is the gate (NULL = disabled, no allocation, no
// per-statement overhead beyond a single null check).
//
// Lifetime: ProfilingAlloc() called from OPTION PROFILING ON; ProfilingFree()
// called from OPTION PROFILING OFF.  ResetPerfCounters() is called from RUN
// only when profiling is currently enabled.
// ---------------------------------------------------------------------------
#define PERF_CMDTOKEN_MAX 1024
uint32_t *g_perf_cmdcount = NULL;      // [PERF_CMDTOKEN_MAX] when enabled
uint32_t *g_perf_subcall_count = NULL; // [MAXSUBFUN]          when enabled
uint64_t *g_perf_subtime_us = NULL;    // [MAXSUBFUN] inclusive (self+callees)
uint64_t *g_perf_subexcl_us = NULL;    // [MAXSUBFUN] exclusive (self only)
uint32_t g_perf_usercmd_count;         // defined (non-C) sub dispatches
uint32_t g_perf_findvar_calls;         // total findvar() calls
uint32_t g_perf_findvar_locals;        // findvar() calls that resolved to a local slot
uint32_t g_perf_findvar_globals;       // findvar() calls that resolved to a global slot
uint64_t g_perf_start_us;              // time_us_64() sampled at program start
int g_localpeak = 0;                   // the local stack's high-water mark since then (P6: g_localtop)
int g_option_profiling = 0;            // OPTION PROFILING - master gate
#ifdef SUBPROFILE
// Per-frame call-stack profiling buffers; allocated with ProfilingAlloc().
uint64_t *g_subentry_us = NULL;
uint64_t *g_subchild_us = NULL;
#endif

void ProfilingAlloc(void)
{
    if (g_perf_cmdcount == NULL)
        g_perf_cmdcount = (uint32_t *)GetMemory(PERF_CMDTOKEN_MAX * sizeof(uint32_t));
    if (g_perf_subcall_count == NULL)
        g_perf_subcall_count = (uint32_t *)GetMemory(MAXSUBFUN * sizeof(uint32_t));
    if (g_perf_subtime_us == NULL)
        g_perf_subtime_us = (uint64_t *)GetMemory(MAXSUBFUN * sizeof(uint64_t));
    if (g_perf_subexcl_us == NULL)
        g_perf_subexcl_us = (uint64_t *)GetMemory(MAXSUBFUN * sizeof(uint64_t));
#ifdef SUBPROFILE
    if (g_subentry_us == NULL)
        g_subentry_us = (uint64_t *)GetMemory(MAXGOSUB * sizeof(uint64_t));
    if (g_subchild_us == NULL)
        g_subchild_us = (uint64_t *)GetMemory(MAXGOSUB * sizeof(uint64_t));
#endif
    /* GetMemory zeros, but be explicit for re-enables.                     */
    memset(g_perf_cmdcount, 0, PERF_CMDTOKEN_MAX * sizeof(uint32_t));
    memset(g_perf_subcall_count, 0, MAXSUBFUN * sizeof(uint32_t));
    memset(g_perf_subtime_us, 0, MAXSUBFUN * sizeof(uint64_t));
    memset(g_perf_subexcl_us, 0, MAXSUBFUN * sizeof(uint64_t));
#ifdef SUBPROFILE
    memset(g_subentry_us, 0, MAXGOSUB * sizeof(uint64_t));
    memset(g_subchild_us, 0, MAXGOSUB * sizeof(uint64_t));
#endif
    g_perf_usercmd_count = 0;
    g_perf_findvar_calls = 0;
    g_perf_findvar_locals = 0;
    g_perf_findvar_globals = 0;
    g_localpeak = 0;
    g_perf_start_us = time_us_64();
}

void PcsFree(void);
void ProfilingFree(void)
{
    PcsFree(); /* stop the sampler before its tables go back to the heap */
    FreeMemorySafe((void **)&g_perf_cmdcount);
    FreeMemorySafe((void **)&g_perf_subcall_count);
    FreeMemorySafe((void **)&g_perf_subtime_us);
    FreeMemorySafe((void **)&g_perf_subexcl_us);
#ifdef SUBPROFILE
    FreeMemorySafe((void **)&g_subentry_us);
    FreeMemorySafe((void **)&g_subchild_us);
#endif
}

void ResetPerfCounters(void)
{
    if (!g_option_profiling)
        return;
    /* Reallocate buffers if needed (e.g. RUN after OPTION PROFILING ON).   */
    ProfilingAlloc();
}

// ---------------------------------------------------------------------------
// PC sampler: OPTION PROFILING ON, SAMPLE
//
// A spare hardware alarm interrupts core 0 every PCS_PERIOD_US.  The handler
// takes the interrupted PC from the exception frame and counts it, and the
// program line being run (CurrentLinePtr), in two open-addressing tables on
// the heap.  cmd_end prints both; a host script resolves the PCs against the
// build's ELF.  An odd period keeps the samples from locking to the 1 ms tick.
// Nothing runs and nothing is allocated unless a program asks for it.
// ---------------------------------------------------------------------------
#include "hardware/timer.h"
#include "hardware/irq.h"
#define PCS_PERIOD_US 97
#define PCS_TIMER PICO_DEFAULT_TIMER_INSTANCE()
pcs_ent_t *g_pcs_pc = NULL;   // [g_pcs_size] PC -> samples
pcs_ent_t *g_pcs_line = NULL; // [g_pcs_size] CurrentLinePtr -> samples
uint32_t g_pcs_size = 0, g_pcs_samples = 0, g_pcs_dropped = 0, g_pcs_dropped_line = 0;
static int pcs_alarm = -1;

static inline void __not_in_flash_func(pcs_add)(pcs_ent_t *t, uint32_t key, uint32_t *dropped)
{
    uint32_t mask = g_pcs_size - 1, h = (key * 2654435761u) >> 8;
    for (int probe = 0; probe < 32; probe++, h++)
    {
        pcs_ent_t *e = &t[h & mask];
        if (e->key == key)
        {
            e->n++;
            return;
        }
        if (e->n == 0)
        {
            e->key = key;
            e->n = 1;
            return;
        }
    }
    (*dropped)++;
}

void __attribute__((used)) __not_in_flash_func(pcs_isr_c)(uint32_t *frame)
{
    PCS_TIMER->intr = 1u << pcs_alarm;
    PCS_TIMER->alarm[pcs_alarm] = PCS_TIMER->timerawl + PCS_PERIOD_US;
    if (g_pcs_pc == NULL)
        return;
    g_pcs_samples++;
    pcs_add(g_pcs_pc, frame[6] & ~1u, &g_pcs_dropped); // stacked PC (basic frame: r0-r3, r12, lr, pc, xpsr)
    pcs_add(g_pcs_line, (uint32_t)CurrentLinePtr, &g_pcs_dropped_line);
}

// Core 0 runs on MSP, so SP at entry is the exception frame.  EXC_RETURN is
// kept on the stack and popped into PC to return.  Thumb-1, for the M0+ too.
// USE_THREADS: a thread runs on PSP, and its frame is there (EXC_RETURN bit 2).
void __attribute__((naked, used, section(".time_critical.pcs_isr"))) pcs_isr(void)
{
    __asm volatile(
#ifdef USE_THREADS
        "mov r0, sp       \n"
        "mov r1, lr       \n"
        "movs r2, #4      \n"
        "tst r1, r2       \n"
        "beq 1f           \n"
        "mrs r0, psp      \n"
        "1:               \n"
#else
        "mov r0, sp       \n"
#endif
        "push {r4, lr}    \n"
        "bl pcs_isr_c     \n"
        "pop {r4, pc}     \n");
}

void PcsStop(void)
{
    if (pcs_alarm < 0)
        return;
    uint irq = hardware_alarm_get_irq_num(pcs_alarm);
    irq_set_enabled(irq, false);
    hw_clear_bits(&PCS_TIMER->inte, 1u << pcs_alarm);
    PCS_TIMER->armed = 1u << pcs_alarm;
    PCS_TIMER->intr = 1u << pcs_alarm;
    irq_remove_handler(irq, pcs_isr);
    hardware_alarm_unclaim(pcs_alarm);
    pcs_alarm = -1;
}

void PcsFree(void)
{
    PcsStop();
    FreeMemorySafe((void **)&g_pcs_pc);
    FreeMemorySafe((void **)&g_pcs_line);
    g_pcs_size = 0;
}

// entries: table size, a power of two
void PcsStart(int entries)
{
    PcsFree();
    g_pcs_size = entries;
    g_pcs_pc = (pcs_ent_t *)GetMemory(entries * sizeof(pcs_ent_t));
    g_pcs_line = (pcs_ent_t *)GetMemory(entries * sizeof(pcs_ent_t));
    g_pcs_samples = g_pcs_dropped = g_pcs_dropped_line = 0;
    pcs_alarm = hardware_alarm_claim_unused(false);
    if (pcs_alarm < 0)
    {
        PcsFree();
        error("No spare timer alarm for SAMPLE");
    }
    uint irq = hardware_alarm_get_irq_num(pcs_alarm);
    irq_set_exclusive_handler(irq, pcs_isr);
    hw_set_bits(&PCS_TIMER->inte, 1u << pcs_alarm);
    irq_set_enabled(irq, true);
    PCS_TIMER->alarm[pcs_alarm] = PCS_TIMER->timerawl + PCS_PERIOD_US;
}
// unsigned char lastcmd[STRINGSIZE];                                           // used to store the last command in case it is needed by the EDIT command
unsigned char PromptString[MAXPROMPTLEN]; // the prompt for input, an empty string means use the default
int ProgramChanged;                       // true if the program in memory has been changed and not saved
#ifdef USE_THREADS
struct s_hash g_hashlist_main[MAXLOCALLIST] = {0}; // the locals in the order made: the running thread's own list
struct s_hash *g_hashlist = g_hashlist_main;       // (Commands.h), the main program's this one
#else
struct s_hash g_hashlist[MAXLOCALLIST] = {0};
#endif
int g_hashlistpointer = 0;
/* P6 F2: the local region (slots 0 to maxlocalvars - 1) is a stack.  Each
   local is made in the next slot up, and g_hashlist lists the live ones in
   the order they were made, each with its level: a level's locals are the
   topmost entries of that level.  g_localtop is the next slot to use. */
#ifdef USE_THREADS
int g_localtop = 0; // (each thread's: Thread.c)
#else
static int g_localtop = 0;
#endif
/* The part of the local region the running code may use: all of it, until a program starts a thread, which is
   given a range of its own (USE_THREADS).  g_localtop starts at LocalBase, and the stack is full at LocalLimit.
   Without USE_THREADS they are 0 and maxlocalvars, as before. */
#ifdef USE_THREADS
int LocalBase = 0;
int LocalLimit = MAXLOCALVARS; // (maxlocalvars while no thread runs: OPTION LOCAL VARIABLES sets both)
#else
#define LocalBase 0
#define LocalLimit maxlocalvars
#endif

// ---------------------------------------------------------------------------
// Local-variable frame tracking (used by the trace cache)
//
// `g_localframe_base` is the index in g_hashlist[] at which the current
// frame's locals start.  `g_framebase_stack[]` saves the previous base on
// every level transition (sub/fun entry, gosub, CFunction call).
// ---------------------------------------------------------------------------
#ifdef SUBPROFILE
int g_localframe_base = 0;       // first hashlist index in current frame
#ifdef USE_THREADS
int g_framebase_stack_main[MAXGOSUB]; // saved bases, one per active level (the main program's;
int *g_framebase_stack = g_framebase_stack_main; // the running thread's: Commands.h)
#else
int g_framebase_stack[MAXGOSUB]; // saved bases, one per active level
#endif
int g_framebase_sp = 0;          // stack pointer / current depth

// Per-frame: which subfun[] index is currently executing (-1 if none).
// Maintained by EnterLocalFrame/LeaveLocalFrame in parallel with the
// frame-base stack.  Used by the trace cache for per-sub opt-in.
int g_current_sub_idx = -1;
#ifdef USE_THREADS
int g_subidx_stack_main[MAXGOSUB];
int *g_subidx_stack = g_subidx_stack_main;
#else
int g_subidx_stack[MAXGOSUB];
#endif

// Push the current frame base on entry to a new local scope (sub/fun, gosub,
// CFunction).  Called *immediately after* g_LocalIndex++.
void EnterLocalFrame(void)
{
    if (g_framebase_sp < GosubLimit)
    {
        g_framebase_stack[g_framebase_sp] = g_localframe_base;
        g_subidx_stack[g_framebase_sp] = g_current_sub_idx;
        if (g_option_profiling)
        {
            g_subentry_us[g_framebase_sp] = time_us_64();
            g_subchild_us[g_framebase_sp] = 0;
        }
        g_framebase_sp++;
    }
    g_localframe_base = g_hashlistpointer;
    /* g_current_sub_idx is left unchanged here; DefinedSubFun overrides it
     * for sub/fun calls right after this returns.  GOSUB/CFun keep the
     * caller's current sub as the "enclosing" context.                    */
}

// Pop one frame on exit from a local scope.  Called *immediately after*
// ClearVars(g_LocalIndex--, true) (which has already removed this frame's
// hashlist entries).
void LeaveLocalFrame(void)
{
    /* Capture which sub we're leaving and accumulate its inclusive time     */
    /* before we pop g_current_sub_idx back to the caller's value.           */
    int leaving_idx = g_current_sub_idx;
    if (g_framebase_sp > 0)
    {
        g_framebase_sp--;
        if (g_perf_subtime_us && leaving_idx >= 0 && leaving_idx < MAXSUBFUN)
        {
            uint64_t entry_us = g_subentry_us[g_framebase_sp];
            uint64_t inclusive = time_us_64() - entry_us;
            uint64_t children = g_subchild_us[g_framebase_sp];
            uint64_t exclusive = (inclusive > children) ? (inclusive - children) : 0;
            g_perf_subtime_us[leaving_idx] += inclusive;
            g_perf_subexcl_us[leaving_idx] += exclusive;
            /* Charge our inclusive time to the parent frame's child total
             * so the parent subtracts us from its own self-time.          */
            if (g_framebase_sp > 0)
                g_subchild_us[g_framebase_sp - 1] += inclusive;
        }
        g_localframe_base = g_framebase_stack[g_framebase_sp];
        g_current_sub_idx = g_subidx_stack[g_framebase_sp];
    }
    else
    {
        g_localframe_base = 0;
        g_current_sub_idx = -1;
    }
}

// Reset all frame-stack state (called from ClearVars(0,...) and on RUN start).
static inline void ResetLocalFrames(void)
{
    g_framebase_sp = 0;
    g_localframe_base = 0;
    g_current_sub_idx = -1;
}
#endif
unsigned char *LibMemory; // This is where the library is stored. At the last flash slot (4)
#ifdef rp2350
/* A RAM library (LIBRARY LOAD file$, RAM) lives in the last RAM slot in PSRAM
   and shadows the flash library: LibMemory points at it while it is active.
   It is released by END and by ClearRuntime (so every RUN starts on the flash
   library and the program's first statement attaches its own again), and the
   prompt's PrepareProgram rebuilds the CSUB table from whichever is current. */
unsigned char *RamLibMemory = NULL;
extern const uint8_t *flash_libmemory;
void RamLibRelease(void)
{
    if (RamLibMemory)
    {
        RamLibMemory = NULL;
        LibMemory = (unsigned char *)flash_libmemory;
        CFunctionLibrary = NULL;
    }
}
#endif
int multi = false;
const char *tokenise_refusal = NULL; // why tokenise refused a program line, for its writer to report (else NULL)
int tokenise_insub = false;          // the program line being saved is in a SUB or FUNCTION (the /* rule)
unsigned char *ProgMemory; // program memory, this is where the program is stored
int PSize;                 // the size of the program stored in ProgMemory[]

int NextData;                // used to track the next item to read in DATA & READ stmts
unsigned char *NextDataLine; // used to track the next line to read in DATA & READ stmts
int g_OptionBase;            // track the state of OPTION BASE
int PrepareProgramExt(unsigned char *, int, unsigned char **, int);
char PreprogramErrMsg[MAXERRMSG];        // Error message from PrepareProgram if it fails
unsigned char *PreprogramErrLine = NULL; // Line pointer where PrepareProgram error occurred

/* ---------------------------------------------------------------------------
   The name index (both chips): every SUB, FUNCTION, CSUB and label of the
   library and the program, by name, for the lookups that have only a name's
   spelling to go on (FindSubFunText, findlabel_text, and findvar's check that
   a new variable is not named like a SUB), and the numbered lines that a
   GOTO, GOSUB, RESTORE, IF or ON names (findline: see LineTargets).  A name read through a symbol
   reaches it once a run (SymS, labind); a name in text (the prompt, EXECUTE,
   CALL, ON, RESTORE, OPTION SYMBOLS OFF, a program saved as text) every time.
   Made in the heap by PrepareProgram, a power of two of 8-byte slots at most
   half full.  A slot keeps the top half of the name's FNV-1a hash (as findvar
   hashes a name: capitals, no suffix), its length, its kind and where it is;
   not the name, which is read from the definition when the rest matches.
   --------------------------------------------------------------------------- */
static void SetPreprogramError(const char *msg, unsigned char *linePtr);
#define NK_SUB 1   // a SUB or CSUB: target is its subfun[] index
#define NK_FUN 2   // a FUNCTION: likewise
#define NK_LABEL 3 // a label: target is its line's T_NEWLINE
#define NK_LINE 4  // a line number used as a target: hash16 is the number, len 1 in the
                   // library, target its T_LINENBR (0 when both modules have the number)
struct s_nameslot
{
    uint16_t hash16;
    uint8_t len;
    uint8_t kind; // 0: empty
    uint32_t target;
};
static struct s_nameslot NameNone[1];           // the index of a program with no names: one empty slot
static struct s_nameslot *NameIndex = NameNone; // in the heap, or NameNone, or NULL (no memory for it)
static uint32_t NameMask;                       // its slots - 1
static int NameSubs;                            // the SUBs, FUNCTIONs and CSUBs in subfun[]

// the heap has been wiped: the index went with it
void MIPS16 NameIndexForget(void)
{
    NameIndex = NameNone;
    NameMask = 0;
}

void MIPS16 NameIndexFree(void)
{
    if (NameIndex != NameNone && NameIndex != NULL)
        FreeMemorySafe((void **)&NameIndex);
    NameIndexForget();
}

static inline uint32_t NameHash(const unsigned char *nm, int nl)
{
    uint32_t hash = FNV_offset_basis;
    while (nl--)
    {
        hash ^= *nm++;
        hash *= FNV_prime;
    }
    return hash;
}

// a label's name, from its line's T_NEWLINE (tokenise puts a label first on its
// line, after any line number)
static const unsigned char *NameOfLabel(unsigned char *line, int *len)
{
    unsigned char *q = line + T_NEWLINE_HDR;
    while (*q == ' ')
        q++;
    if (*q == T_LINENBR)
    {
        q += 3;
        while (*q == ' ')
            q++;
    }
    *len = q[1]; // (q[0] is T_LABEL)
    return q + 2;
}

// the spelling of slot s
static const unsigned char *NameOfSlot(const struct s_nameslot *s, int *len)
{
    const unsigned char *nv;
    if (s->kind == NK_LABEL)
        return NameOfLabel((unsigned char *)s->target, len);
    unsigned char *p = subfun[s->target] + sizeof(CommandToken);
    skipspace(p);
    NameView(p, &nv, len);
    return nv;
}

// is slot s the name nm (nl characters, in capitals)?
static inline int NameIs(const struct s_nameslot *s, const unsigned char *nm, int nl, uint32_t hash)
{
    int l;
    const unsigned char *sv;
    if (s->hash16 != (hash >> 16) || s->len != nl)
        return 0;
    sv = NameOfSlot(s, &l);
    while (nl--)
        if (mytoupper(*sv++) != *nm++)
            return 0;
    return 1;
}

// put a name in the index: returns the slot of the same name already there (a
// duplicate, left as it was), or NULL when it was added.  SUBs, FUNCTIONs and
// CSUBs share one set of names; labels have their own, global to the library
// and the program together.
static struct s_nameslot MIPS16 *NameAdd(const unsigned char *nv, int nl, int kind, uint32_t target)
{
    unsigned char nm[MAXVARLEN];
    uint32_t i;
    if (nl <= 0 || nl >= MAXVARLEN)
        return NULL; // (the save refuses such a name: only a damaged image has one)
    for (i = 0; i < (uint32_t)nl; i++)
        nm[i] = mytoupper(nv[i]);
    uint32_t hash = NameHash(nm, nl);
    for (i = hash & NameMask; NameIndex[i].kind; i = (i + 1) & NameMask)
    {
        if (NameIndex[i].kind != NK_LINE && (NameIndex[i].kind == NK_LABEL) == (kind == NK_LABEL) && NameIs(&NameIndex[i], nm, nl, hash))
            return &NameIndex[i]; // (a SUB and a FUNCTION may not share a name either)
    }
    NameIndex[i].hash16 = hash >> 16;
    NameIndex[i].len = nl;
    NameIndex[i].kind = kind;
    NameIndex[i].target = target;
    return NULL;
}

// the labels in one module (from its start p): counted (add == 0) or added;
// returns how many, or -1 for a duplicate label (the error set).  *numbered
// (if not NULL) counts its numbered lines.
static int MIPS16 NameLabels(unsigned char *p, int add, int ErrAbort, int *numbered)
{
    unsigned char *const plimit = p + MAX_PROG_SIZE;
    unsigned char *lastp = p;
    int n = 0;
    while (p < plimit && !(p[0] == 0 && p[1] == 0))
    {
        if (p[0] == T_NEWLINE)
        {
            unsigned char skip = p[1];
            unsigned char *q = p + T_NEWLINE_HDR;
            while (*q == ' ')
                q++;
            if (q[0] == T_LINENBR)
            {
                if (numbered != NULL)
                    (*numbered)++;
                q += 3;
                while (*q == ' ')
                    q++;
            }
            if (q[0] != T_LABEL && skip >= 3 && skip != T_NEWLINE_SKIP_NONE && skip != 0xFF)
            {
                p += skip; // (a line without a label)
                continue;
            }
            lastp = p;
            p += T_NEWLINE_HDR;
            continue;
        }
        if (p[0] == T_LINENBR)
        {
            p += 3;
            continue;
        }
        if (p[0] == T_LABEL)
        {
            n++;
            if (add && NameAdd(p + 2, p[1], NK_LABEL, (uint32_t)lastp) != NULL && ErrAbort)
            {
                SetPreprogramError("Duplicate label", lastp);
                return -1;
            }
            p += p[1] + 2;
            continue;
        }
        p++;
    }
    return n;
}

/* Line numbers used as targets (Peter, 2026-10-02): only the lines that GOTO,
   GOSUB, RESTORE, IF ... THEN n / ELSE n / GOTO n and ON ... GOTO/GOSUB lists
   name by a number go in the index, so a long numbered program does not fill
   it.  A target written as an expression is not seen, and findline walks for
   it as before; a number seen that is not a line takes no slot. */
static unsigned short LnGOTO, LnGOSUB, LnRESTORE, LnON;

static inline uint32_t LineHash(int nbr)
{
    uint32_t hash = (FNV_offset_basis ^ (nbr & 0xff)) * FNV_prime;
    return (hash ^ ((nbr >> 8) & 0xff)) * FNV_prime;
}

// the line number at *pp (after spaces), or -1; *pp is left after it
static int MIPS16 LineTargetAt(unsigned char **pp)
{
    unsigned char *p = *pp;
    int n = 0;
    skipspace(p);
    if (!isdigit(*p))
    {
        *pp = p;
        return -1;
    }
    while (isdigit(*p))
    {
        if (n <= MAXLINENBR)
            n = n * 10 + (*p - '0');
        p++;
    }
    *pp = p;
    return n <= MAXLINENBR ? n : -1;
}

// the line-number targets of one module's statements, from n on: stored in
// list, or only counted if it is NULL; returns n plus how many
static int MIPS16 LineTargets(unsigned char *p, uint16_t *list, int n)
{
    unsigned char *const plimit = p + MAX_PROG_SIZE;
    while (*p != 0xff && p < plimit)
    {
        p = GetNextCommand(p, NULL, NULL); // (the rest of the statement before is stepped over)
        if (*p == 0)
            break;
        CommandToken tkn = commandtbl_at(p);
        unsigned char *q = p + sizeof(CommandToken);
        int t;
        if (tkn == LnGOTO || tkn == LnGOSUB || tkn == LnRESTORE)
        {
            if ((t = LineTargetAt(&q)) >= 0)
            {
                if (list != NULL)
                    list[n] = t;
                n++;
            }
        }
        else if (tkn == cmdIF || tkn == LnON)
        {
            while (*q)
            {
                if (*q == '"')
                { // (a string: nothing in it is a target)
                    q++;
                    while (*q && *q != '"')
                        q++;
                    if (*q)
                        q++;
                    continue;
                }
                if (*q == tokenTHEN || *q == tokenELSE || *q == tokenGOTO || *q == tokenGOSUB)
                {
                    int onlist = (tkn == LnON && (*q == tokenGOTO || *q == tokenGOSUB));
                    q++;
                    skipspace(q);
                    CommandToken c = commandtbl_at(q); // THEN GOTO n, ELSE GOSUB n ...
                    if (c == LnGOTO || c == LnGOSUB || c == LnRESTORE)
                        q += sizeof(CommandToken);
                    while (1)
                    {
                        if ((t = LineTargetAt(&q)) >= 0)
                        {
                            if (list != NULL)
                                list[n] = t;
                            n++;
                        }
                        else if (onlist)
                            while (*q && *q != ',') // (a label in the list)
                                q++;
                        skipspace(q);
                        if (!onlist || *q != ',')
                            break;
                        q++;
                    }
                    continue;
                }
                q++;
            }
        }
    }
    return n;
}

static int LineCmp(const void *a, const void *b)
{
    return (int)*(const uint16_t *)a - (int)*(const uint16_t *)b;
}

// the distinct line-number targets of the library and the program, sorted,
// in a block of the heap (*out, for the caller to free); 0 if there are none
// or there is not the memory to list them (findline then walks for every one)
static int MIPS16 LineTargetsGather(uint16_t **out)
{
    int n, i, j;
    uint16_t *t;
    LnGOTO = GetCommandValue((unsigned char *)"GoTo");
    LnGOSUB = GetCommandValue((unsigned char *)"GoSub");
    LnRESTORE = GetCommandValue((unsigned char *)"Restore");
    LnON = GetCommandValue((unsigned char *)"On");
    n = LineTargets(ProgMemory, NULL, LibPresent() ? LineTargets(LibMemory, NULL, 0) : 0);
    if (n == 0 || (t = (uint16_t *)GetMemoryNull(n * sizeof(uint16_t))) == NULL)
        return 0;
    LineTargets(ProgMemory, t, LibPresent() ? LineTargets(LibMemory, t, 0) : 0);
    qsort(t, n, sizeof(uint16_t), LineCmp);
    for (i = j = 0; i < n; i++)
        if (j == 0 || t[j - 1] != t[i])
            t[j++] = t[i];
    *out = t;
    return j;
}

// line nbr (its T_LINENBR at target) in the index: the first of a module's
// lines of that number; one in each module leaves neither, as findline
// prefers the module that is running
static void MIPS16 LineAdd(int nbr, unsigned char *target, int lib)
{
    uint32_t i;
    for (i = LineHash(nbr) & NameMask; NameIndex[i].kind; i = (i + 1) & NameMask)
        if (NameIndex[i].kind == NK_LINE && NameIndex[i].hash16 == nbr)
        {
            if (NameIndex[i].len != lib)
                NameIndex[i].target = 0;
            return;
        }
    NameIndex[i].hash16 = nbr;
    NameIndex[i].len = lib;
    NameIndex[i].kind = NK_LINE;
    NameIndex[i].target = (uint32_t)target;
}

// is nbr in the sorted list of n targets?
static int MIPS16 LineListed(const uint16_t *list, int n, int nbr)
{
    int lo = 0, hi = n;
    while (lo < hi)
    {
        int mid = (lo + hi) >> 1;
        if (list[mid] == nbr)
            return 1;
        if (list[mid] < nbr)
            lo = mid + 1;
        else
            hi = mid;
    }
    return 0;
}

// the numbered lines of one module that are targets, into the index (walked
// as findline walks: by the skip bytes, or byte by byte where there is none)
static void MIPS16 NameLines(unsigned char *p, const uint16_t *list, int n, int lib)
{
    unsigned char *const plimit = p + MAX_PROG_SIZE;
    while (p < plimit && !(p[0] == 0 && p[1] == 0) && p[0] != 0xff)
    {
        if (p[0] == T_NEWLINE)
        {
            unsigned char skip = p[1];
            if (p[T_NEWLINE_HDR] == T_LINENBR)
            {
                int nbr = (p[T_NEWLINE_HDR + 1] << 8) | p[T_NEWLINE_HDR + 2];
                if (LineListed(list, n, nbr))
                    LineAdd(nbr, p + T_NEWLINE_HDR, lib);
            }
            if (skip >= 3 && skip != T_NEWLINE_SKIP_NONE && skip != 0xFF)
                p += skip;
            else
                p += T_NEWLINE_HDR;
            continue;
        }
        if (p[0] == T_LINENBR)
        {
            int nbr = (p[1] << 8) | p[2];
            if (LineListed(list, n, nbr))
                LineAdd(nbr, p, lib);
            p += 3;
            continue;
        }
        p++;
    }
}

// the line numbered nbr from the index, or NULL if it is not there (findline
// then walks for it)
static inline unsigned char *LineFind(int nbr)
{
    for (uint32_t i = LineHash(nbr) & NameMask; NameIndex[i].kind; i = (i + 1) & NameMask)
        if (NameIndex[i].kind == NK_LINE && NameIndex[i].hash16 == nbr)
            return (unsigned char *)NameIndex[i].target;
    return NULL;
}

// make the index for the nsubs entries of subfun[], the labels of the library
// and the program, and the numbered lines that are targets; returns 1 for an
// error (set) if ErrAbort, else 0.  With no memory for it (only possible at
// the command prompt: RUN starts with an empty heap) the index is left
// absent, and a name lookup reports that.
static int MIPS16 NameIndexBuild(int nsubs, int ErrAbort)
{
    int n, size, i, numbered = 0, nt = 0;
    uint16_t *targets = NULL;
    NameIndexFree();
    NameSubs = nsubs;
    n = nsubs + (LibPresent() ? NameLabels(LibMemory, 0, 0, &numbered) : 0) + NameLabels(ProgMemory, 0, 0, &numbered);
    if (numbered)
        nt = LineTargetsGather(&targets);
    n += nt;
    if (n == 0)
        return 0; // (NameNone)
    for (size = 16; size < 2 * n; size <<= 1)
        ;
    NameIndex = (struct s_nameslot *)GetMemoryNull(size * sizeof(struct s_nameslot));
    if (NameIndex == NULL)
    { // the program can do without the bindings, but not without the index
        SymBindFree();
        NameIndex = (struct s_nameslot *)GetMemoryNull(size * sizeof(struct s_nameslot));
    }
    if (NameIndex == NULL)
    {
        FreeMemorySafe((void **)&targets);
        if (ErrAbort)
            error("Not enough memory");
        NameMask = 0;
        return 0;
    }
    NameMask = size - 1;
    for (i = 0; i < nsubs; i++)
    {
        const unsigned char *nv;
        int nl;
        unsigned char *p = subfun[i] + sizeof(CommandToken);
        skipspace(p);
        NameView(p, &nv, &nl);
        if (NameAdd(nv, nl, commandtbl_decode(subfun[i]) == cmdFUN ? NK_FUN : NK_SUB, i) != NULL && ErrAbort)
        {
            FreeMemorySafe((void **)&targets);
            SetPreprogramError("Duplicate name", subfun[i]);
            return 1;
        }
    }
    if ((LibPresent() && NameLabels(LibMemory, 1, ErrAbort, NULL) < 0) || NameLabels(ProgMemory, 1, ErrAbort, NULL) < 0)
    {
        FreeMemorySafe((void **)&targets);
        return 1;
    }
    if (nt)
    {
        if (LibPresent())
            NameLines(LibMemory, targets, nt, 1);
        NameLines(ProgMemory, targets, nt, 0);
        FreeMemorySafe((void **)&targets);
    }
    return 0;
}

// after RestoreContext has put back a heap: the index in it is not this program's
void MIPS16 NameIndexRebuild(void)
{
    NameIndexForget();
    NameIndexBuild(NameSubs, 0);
}

// the first slot of a name of the kinds in kinds (a bit per kind), or NULL
static struct s_nameslot *NameFind(const unsigned char *nm, int nl, uint32_t hash, int kinds)
{
    if (NameIndex == NULL)
        error("Not enough memory for the index of names");
    for (uint32_t i = hash & NameMask; NameIndex[i].kind; i = (i + 1) & NameMask)
        if (((kinds >> NameIndex[i].kind) & 1) && NameIs(&NameIndex[i], nm, nl, hash))
            return &NameIndex[i];
    return NULL;
}

// Helper function to find the T_NEWLINE that starts a line containing the given pointer
// Returns the original pointer if it already points to T_NEWLINE or if not found
static unsigned char *FindLineStart(unsigned char *linePtr, unsigned char *memStart)
{
    char *p, *tp;

    if (!linePtr || *linePtr == T_NEWLINE)
        return linePtr;

    // Search for the start of the line (similar to error() function logic)
    tp = p = (char *)memStart;
    while (*p != 0xff)
    {
        while (*p)
            p++; // look for the zero marking the start of an element
        if (p >= (char *)linePtr || p[1] == 0)
        { // the previous line was the one that we wanted
            return (unsigned char *)tp;
        }
        if (p[1] == T_NEWLINE)
        {
            tp = ++p; // save because it might be the line we want
            p++;      // Phase A1: also step over the skip byte (so unconditional p++ below lands on line content)
        }
        p++; // step over the zero marking the start of the element
        skipspace(p);
        if (p[0] == T_LABEL)
            p += p[1] + 2; // skip over the label
    }
    return linePtr; // fallback to original
}

// Helper function to set error info for PrepareProgram errors
// This mimics what error() does for setting editor position but without longjmp
static void SetPreprogramError(const char *msg, unsigned char *linePtr)
{
    strcpy(PreprogramErrMsg, msg);
    PreprogramErrLine = linePtr;

    // Set editor position if the line is in program memory
    if (linePtr && linePtr >= ProgMemory && linePtr < ProgMemory + MAX_PROG_SIZE)
    {
        // Find the T_NEWLINE that starts this line (editor needs this)
        StartEditPoint = FindLineStart(linePtr, ProgMemory);
        StartEditChar = 0;
    }
    else if (linePtr && LibPresent() &&
             linePtr >= LibMemory && linePtr < LibMemory + MAX_PROG_SIZE)
    {
        // In library - can't edit, but still set for display purposes
        StartEditPoint = NULL;
        StartEditChar = 0;
    }
    else
    {
        StartEditPoint = NULL;
        StartEditChar = 0;
    }
}

// Print PrepareProgram error with line info (similar to error() output)
// This displays the line number, source line, and error message
void PrintPreprogramError(void)
{
    char tstr[STRINGSIZE * 2];
    unsigned char linebuf[STRINGSIZE];
    int line_num;
    char *p, *tp;
    unsigned char *linePtr = PreprogramErrLine;

    if (linePtr)
    {
        // Determine if we're in program memory or library
        unsigned char *memStart = ProgMemory;
        unsigned char *memEnd = ProgMemory + MAX_PROG_SIZE;
        int isLibrary = 0;

        if (LibPresent() &&
            linePtr >= LibMemory && linePtr < LibMemory + MAX_PROG_SIZE)
        {
            memStart = LibMemory;
            memEnd = LibMemory + MAX_PROG_SIZE;
            isLibrary = 1;
        }

        if (linePtr >= memStart && linePtr < memEnd)
        {
            // Handle case where linePtr doesn't point to T_NEWLINE
            // (similar to error() function logic)
            if (*linePtr != T_NEWLINE)
            {
                // Search for the start of the line
                tp = p = (char *)memStart;
                while (*p != 0xff)
                {
                    while (*p)
                        p++; // look for the zero marking the start of an element
                    if (p >= (char *)linePtr || p[1] == 0)
                    { // the previous line was the one that we wanted
                        linePtr = (unsigned char *)tp;
                        break;
                    }
                    if (p[1] == T_NEWLINE)
                    {
                        tp = ++p; // save because it might be the line we want
                        p++;      // Phase A1: step over skip byte
                    }
                    p++; // step over the zero marking the start of the element
                    skipspace(p);
                    if (p[0] == T_LABEL)
                        p += p[1] + 2; // skip over the label
                }
            }

            // Get the line number and source text
            llist(linebuf, linePtr);
            if (isLibrary)
            {
                sprintf(tstr, "[LIBRARY] %s\r\n", linebuf);
            }
            else
            {
                line_num = CountLines(linePtr);
                sprintf(tstr, "[%d] %s\r\n", line_num, linebuf);
            }
            MMPrintString(tstr);
        }
    }

    // Print the error message
    sprintf(tstr, "Error: %s\r\n", PreprogramErrMsg);
    MMPrintString(tstr);
}
int ProgramValid = 1; // 0 = program has errors (cannot run), 1 = valid/runnable
extern uint32_t core1stack[];
;

#if defined(MMFAMILY)
unsigned char FunKey[NBRPROGKEYS][MAXKEYLEN + 1]; // data storage for the programmable function keys
#endif

uint32_t DefinedSubFunMem;   // A call's arguments are being processed, in case of an error: DefinedSubFun's argument block, or 2 by a compiled call (core/Stream.c), which has none
int DefinedSubFunLocalIndex; // Records LocalIndex at start of DefinedSubFun in case of an error
int SkipLevels;              // what an error that is skipped puts back: g_LocalIndex | gosubindex << 16 of the statement (-1: they are as
                             // error() left them, and right).  Each ExecuteProgram has its own: it keeps the outer one's meanwhile
static void SetCall(uint32_t mem);
// A call whose arguments are being read can be an argument itself, a(f(1), g(2)): its block keeps the two values above
// of the call it is in, which are put back when its own arguments are done, and error() undoes each call of the chain
// (it undid the innermost only, and none after an argument's FUNCTION had been called: under ON ERROR SKIP the SUB
// returned twice, and its second END SUB cleared the program's variables; 30 Dec 2026). A body starts with none:
// ExecuteProgram, whose ON ERROR SKIP catches the body's errors.  (As the CMM2's.)
/* Characters that can appear inside a numeric literal: 0-9 . + - E e.
   This sits on the hottest path in the interpreter - getvalue() scans every
   numeric literal each time an expression is evaluated - so the test must
   stay a single table load. MMBasic.c is compiled -Os, where the equivalent
   compare chain is ~7 instructions; using it everywhere cost PICORP2350 about
   7% in 6.03.02b2. Only the flash-tight PICOMITEMIN uses the inline test. */
/* RAM-resident strlen/strchr for the interpreter loop.  ExecuteProgram, getvalue,
   findvar, cmd_for and makeargs call these on every statement; newlib's copies sit
   in flash and their address shifts with every unrelated code-size change, which
   moved the interpreter's speed by ~5% between otherwise identical builds. */
__attribute__((optimize("no-tree-loop-distribute-patterns"), section(".time_critical.strlen")))
size_t
strlen(const char *s)
{
    const char *p = s;
    while (*p)
        p++;
    return (size_t)(p - s);
}
__attribute__((optimize("no-tree-loop-distribute-patterns"), section(".time_critical.strchr"))) char *strchr(const char *s, int c)
{
    for (;; s++)
    {
        if (*s == (char)c)
            return (char *)s;
        if (!*s)
            return NULL;
    }
}

#if defined(PICOMITEMIN)
static inline int isnumchar(int c)
{
    return (c >= '0' && c <= '9') || c == '.' || c == '+' || c == '-' || c == 'E' || c == 'e';
}
#define ISNUMCHAR(c) isnumchar((uint8_t)(c))
#else
#if defined(rp2350)
#define DIGIT_TABLE_QUAL /* .data: single-cycle SRAM, identical to 6.03.02b1 */
#else
/* RP2040: const puts the table in .rodata, keeping it OUT of the RAM-resident
   .data region below the 4 KB-aligned AllMemory heap - VGAUSB's 100 KB heap
   depends on that region staying under a page boundary. */
#define DIGIT_TABLE_QUAL const
#endif
DIGIT_TABLE_QUAL char digit[256] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // 0
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // 0x10
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 1, 1, 0, // 0x20
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, // 0x30
    0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // 0x40
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // 0x50
    0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // 0x60
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // 0x70
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // 0x80
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // 0x90
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // 0xA0
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // 0xB0
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // 0xC0
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // 0xD0
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // 0xE0
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0  // 0xF0
};
#define ISNUMCHAR(c) digit[(uint8_t)(c)]
#endif
///////////////////////////////////////////////////////////////////////////////////////////////
// Global information used by operators and functions
//
MMFLOAT farg1, farg2, fret;          // the two float arguments and returned value
long long int iarg1, iarg2, iret;    // the two integer arguments and returned value
unsigned char *sarg1, *sarg2, *sret; // the two string arguments and returned value
int targ;                            // the type of the returned value

////////////////////////////////////////////////////////////////////////////////////////////////
// Global information used by functions
// functions use targ, fret and sret as defined for operators (above)
unsigned char *ep; // pointer to the argument to the function terminated with a zero byte.
                   // it is NOT trimmed of spaces

////////////////////////////////////////////////////////////////////////////////////////////////
// Global information used by commands
//
int cmdtoken;                                       // Token number of the command
unsigned char *cmdline;                             // Command line terminated with a zero unsigned char and trimmed of spaces
unsigned char *nextstmt;                            // Pointer to the next statement to be executed.
unsigned char *CurrentLinePtr, *SaveCurrentLinePtr; // Pointer to the current line (used in error reporting)
unsigned char *CmdTokenPtr;                         // the command token of the statement being run (cmdline may point to a copy of its arguments)
unsigned char *ContinuePoint;                       // Where to continue from if using the continue statement
int ContinueLocalIndex;                             // and the SUB/FUNCTION level it was at (a break in a SUB)
unsigned char *ContinueLine;                        // and its line, for the errors of the rest of that line
unsigned char *ContinueProgram;                     // and its program (ProgMemory: a slot's, with FLASH RUN)

extern int TraceOn;
extern unsigned char *TraceBuff[TRACE_BUFF_SIZE];
extern int TraceBuffIndex; // used for listing the contents of the trace buffer
extern long long int CallCFunction(unsigned char *CmdPtr, unsigned char *ArgList, unsigned char *DefP, unsigned char *CallersLinePtr);

/////////////////////////////////////////////////////////////////////////////////////////////////
// Functions only used within MMBasic.c
//
// void getexpr(unsigned char *);
// void checktype(int *, int);
unsigned char *getvalue(unsigned char *p, MMFLOAT *fa, long long int *ia, unsigned char **sa, int *oo, int *ta);
unsigned char tokenTHEN, tokenELSE, tokenGOTO, tokenEQUAL, tokenTO, tokenSTEP, tokenWHILE, tokenUNTIL, tokenGOSUB, tokenAS, tokenFOR;
int opPOWER = E_END; // ^'s operator index (getvalue's ro), for a unary minus's powers (issue #96)
unsigned short cmdIF, cmdENDIF, cmdEND_IF, cmdELSEIF, cmdELSE_IF, cmdELSE, cmdSELECT_CASE, cmdFOR, cmdNEXT, cmdWHILE, cmdENDSUB, cmdENDFUNCTION, cmdLOCAL, cmdSTATIC, cmdCASE, cmdDO, cmdLOOP, cmdCASE_ELSE, cmdEND_SELECT;
unsigned short cmdSUB, cmdFUN, cmdCFUN, cmdCSUB, cmdIRET, cmdComment, cmdEndComment;
#ifdef rp2350
static unsigned short cmdDIM, cmdCONST; // (PrepareProgramExt counts the globals they declare)
#endif
#ifdef STRUCTENABLED
unsigned short cmdTYPE, cmdEND_TYPE; // Structure type definition commands
#endif
uint32_t heapend;
uint32_t stackwarn; // heapend + 1K: a stack below this is noted by StackNearLimit
#ifdef USE_THREADS
uint32_t StackFloor; // the running stack's floor: heapend for the main program, a thread's own (MMBasic.h)
#endif
uint32_t StackLow;  // the lowest stack noted since the last prompt, 0 for none (warned at the prompt)
int StackLowDepth;  // g_LocalIndex when it was noted

#ifdef STRUCTENABLED
// Calculate the natural alignment needed for a structure (used to pad arrays of structs)
static int GetStructAlignment(struct s_structdef *sd)
{
    int max_align = 1;

    for (int i = 0; i < sd->num_members; i++)
    {
        struct s_structmember *sm = &sd->members[i];
        int align = 1;

        if (sm->type == T_INT || sm->type == T_NBR)
        {
            align = sizeof(long long int);
        }
        else if (sm->type == T_STRUCT)
        {
            if (sm->size >= 0 && sm->size < g_structcnt && g_structtbl[sm->size] != NULL)
                align = GetStructAlignment(g_structtbl[sm->size]);
            else
                align = sizeof(long long int); // Safe default for unknown nested struct
        }

        if (align > max_align)
            max_align = align;
    }

    return max_align;
}
#endif
/********************************************************************************************************************************************
 Program management
 Includes the routines to initialise MMBasic, start running the interpreter, and to run a program in memory
*********************************************************************************************************************************************/

// every variable number's record with no global made: a local slot's in its
// chunk if the stack has reached it, else (and every global slot) free; at
// boot, and whenever the globals go or the split moves
void InitVarSlots(void)
{
    for (int i = 0; i < MAXVARS; i++)
    {
        struct s_vartbl *c = i < maxlocalvars ? g_varmem.lchunk[i / VARCHUNK] : NULL;
        g_slotrec[i] = c != NULL ? &c[i % VARCHUNK] : &g_emptyrec;
    }
}

// the local stack has reached chunk c of the local slots: its records, kept
// for the run (they are cleared as their locals go)
static void VarLocalChunk(int c)
{
    struct s_vartbl *r = (struct s_vartbl *)GetVarMemory(VARCHUNK * sizeof(struct s_vartbl));
    g_varmem.lchunk[c] = r;
    for (int k = 0; k < VARCHUNK && c * VARCHUNK + k < maxlocalvars; k++)
        g_slotrec[c * VARCHUNK + k] = &r[k];
}

// a record of its own, not one of the placeholders shared by free and blocked slots
static inline bool VarRecordReal(struct s_vartbl *r)
{
    return r != &g_emptyrec && r != &g_blockedrec;
}

// the heap has been wiped: the chunks went with it, and so did every global
void VarChunksForget(void)
{
    memset(&g_varmem, 0, sizeof(g_varmem));
    InitVarSlots();
}

// A command about to take nearly the whole heap as one buffer (EDIT, LIBRARY
// SAVE, LOAD, AUTOSAVE APPEND, XMODEM) gives back first what is made again
// before it is next needed (RestoreContext the same, for the variables that
// come back): the index of names and the symbol bindings with
// the parameter layouts (PrepareProgram makes them, RestoreContext too), the
// table of multi-line IFs (PrepareProgram's too: the prompt has made it again
// even when no program has run), and the chunks of variables' records (RUN
// seeds them; until then a variable takes a chunk as it needs one).  Every
// variable must have been cleared and the user's interrupts stopped, so that
// nothing is left to write to a record.
void MIPS16 HeapReleaseForBuffer(void)
{
    int c;
    NameIndexFree();
    SymBindFree();
    IfTableFree();
    LoadedFontFree();
    for (c = 0; c < g_varmem.chunks; c++)
        FreeMemorySafe((void **)&g_varmem.chunk[c]);
    for (c = 0; c < (int)(sizeof(g_varmem.lchunk) / sizeof(g_varmem.lchunk[0])); c++)
        if (g_varmem.lchunk[c] != NULL)
            FreeMemorySafe((void **)&g_varmem.lchunk[c]);
    VarChunksForget();
}

// the globals have gone (CLEAR, RUN...; their data already freed): every slot
// free, and the chunks' records handed out again from the first.  The chunks
// stay until the heap is wiped: IR, KEYPAD, PLAY STREAM and TCP STREAM can
// still be writing to a global's value, and CLEAR does not stop them, so that
// memory must not become something else's.
static void VarRecordsReset(void)
{
    g_varmem.free = NULL;
    g_varmem.cur = 0;
    g_varmem.next = g_varmem.chunks ? g_varmem.chunk[0] : NULL;
    g_varmem.end = g_varmem.chunks ? g_varmem.chunk[0] + VARCHUNK : NULL;
    InitVarSlots();
}

// one chunk of globals' records and one of locals' at RUN, at the top of the
// empty heap, so a program with up to VARCHUNK of each cannot run out of heap
// making one
void VarChunkSeed(void)
{
    if (g_varmem.lchunk[0] == NULL)
        VarLocalChunk(0);
    if (g_varmem.chunks == 0)
    {
        struct s_vartbl *r = (struct s_vartbl *)GetVarMemory(VARCHUNK * sizeof(struct s_vartbl));
        g_varmem.chunk[g_varmem.chunks++] = r;
        g_varmem.cur = 0;
        g_varmem.next = r;
        g_varmem.end = r + VARCHUNK;
    }
}

#ifdef rp2350
// the globals the program and the library declare (PrepareProgramExt counts
// them for VarChunkReserve)
static int g_DeclaredGlobals;

// RUN (PrepareProgram): the records of the globals the program declares, in
// the SRAM heap, before the program's arrays can fill it.  Taken later, as
// each chunk filled, they found the SRAM heap full in a program with large
// arrays (Prince of Pico: 192 variables, then "Not enough memory for 2048
// bytes" with 6 MB of PSRAM free).  As many as the SRAM heap holds, and only
// with PSRAM, where the arrays would otherwise take the SRAM; a global the
// count does not see (made without DIM, by EXECUTE) takes a chunk when it
// needs one, from PSRAM if the SRAM heap is full (GetVarMemory).
static void VarChunkReserve(int globals)
{
    if (!PSRAMsize || g_varmem.chunks == 0)
        return; // (no seed: the heap was given to a buffer, and chunks come as needed)
    // (not limited to maxglobalvars: the program's OPTION LOCAL VARIABLES, which
    // moves the split, has not run yet; the chunk table holds every global slot)
    while (g_varmem.chunks * VARCHUNK < globals && g_varmem.chunks < (int)(sizeof(g_varmem.chunk) / sizeof(g_varmem.chunk[0])))
    {
        struct s_vartbl *r = (struct s_vartbl *)GetSRAMMemoryNull(VARCHUNK * sizeof(struct s_vartbl));
        if (r == NULL)
            return;
        g_varmem.chunk[g_varmem.chunks++] = r; // (VarRecordTake moves on to it when the one before is full)
    }
}

// the names a DIM, CONST or STATIC statement at p (its command token) declares:
// its commas outside brackets and strings, before any comment, plus one (a
// function's token opens a bracket, as getcsargs has it)
static int DeclaredNames(unsigned char *p)
{
    int n = 1, depth = 0;
    for (p += sizeof(CommandToken); *p && *p != '\''; p++)
    {
        if (*p == '"')
        {
            while (*++p && *p != '"')
                ;
            if (*p == 0)
                break;
        }
        else if (*p == '(' || (tokentype(*p) & T_FUN))
            depth++;
        else if (*p == ')')
            depth--;
        else if (*p == ',' && depth == 0)
            n++;
    }
    return n;
}
#endif

// a zeroed record for the global about to be made in slot: an erased global's,
// else the next unused one in the chunks, else one of a new chunk.  Called
// before anything else is allocated for the variable, so "not enough memory"
// leaves nothing behind; a record already in the slot (a failed DIM's) is used
// again.
static void VarRecordTake(int slot)
{
    struct s_vartbl *r = g_slotrec[slot];
    if (!VarRecordReal(r))
    {
        if ((r = g_varmem.free) != NULL)
            memcpy(&g_varmem.free, r->name, sizeof(g_varmem.free));
        else
        {
            if (g_varmem.next == g_varmem.end)
            {
                if (g_varmem.cur + 1 < g_varmem.chunks)
                    r = g_varmem.chunk[++g_varmem.cur]; // one CLEAR left
                else
                {
                    r = (struct s_vartbl *)GetVarMemory(VARCHUNK * sizeof(struct s_vartbl));
                    g_varmem.chunk[g_varmem.chunks] = r;
                    g_varmem.cur = g_varmem.chunks++;
                }
                g_varmem.next = r;
                g_varmem.end = r + VARCHUNK;
            }
            r = g_varmem.next++;
        }
        g_slotrec[slot] = r;
    }
    memset(r, 0, sizeof(struct s_vartbl));
}

// ERASE: the global in slot has gone, its data freed; its record goes on the
// free list and the slot is left free, or blocked when a probe must pass it.
// The link is kept in the name, which no background writer touches.
static void VarRecordRelease(int slot, bool blocked)
{
    struct s_vartbl *r = g_slotrec[slot];
    memcpy(r->name, &g_varmem.free, sizeof(g_varmem.free));
    g_varmem.free = r;
    g_slotrec[slot] = blocked ? &g_blockedrec : &g_emptyrec;
}

// Initialise MMBasic
void MIPS16 InitBasic(void)
{
    DefaultType = T_NBR;
    CommandTableSize = (sizeof(commandtbl) / sizeof(struct s_tokentbl));
    TokenTableSize = (sizeof(tokentbl) / sizeof(struct s_tokentbl));

#ifdef STRUCTENABLED
    // Initialize structure type table pointers to NULL
    for (int i = 0; i < MAX_STRUCT_TYPES; i++)
    {
        g_structtbl[i] = NULL;
    }
    g_structcnt = 0;
#endif

    ClearProgram(true);

    // load the commonly used tokens
    // by looking them up once here performance is improved considerably
    tokenTHEN = GetTokenValue((unsigned char *)"Then");
    tokenELSE = GetTokenValue((unsigned char *)"Else");
    tokenGOTO = GetTokenValue((unsigned char *)"GoTo");
    tokenEQUAL = GetTokenValue((unsigned char *)"=");
    opPOWER = GetTokenValue((unsigned char *)"^") - C_BASETOKEN;
    tokenTO = GetTokenValue((unsigned char *)"To");
    tokenSTEP = GetTokenValue((unsigned char *)"Step");
    tokenWHILE = GetTokenValue((unsigned char *)"While");
    tokenUNTIL = GetTokenValue((unsigned char *)"Until");
    tokenGOSUB = GetTokenValue((unsigned char *)"GoSub");
    tokenAS = GetTokenValue((unsigned char *)"As");
    tokenFOR = GetTokenValue((unsigned char *)"For");
    cmdLOOP = GetCommandValue((unsigned char *)"Loop");
    cmdIF = GetCommandValue((unsigned char *)"If");
    cmdENDIF = GetCommandValue((unsigned char *)"EndIf");
    cmdEND_IF = GetCommandValue((unsigned char *)"End If");
    cmdELSEIF = GetCommandValue((unsigned char *)"ElseIf");
    cmdELSE_IF = GetCommandValue((unsigned char *)"Else If");
    cmdELSE = GetCommandValue((unsigned char *)"Else");
    cmdSELECT_CASE = GetCommandValue((unsigned char *)"Select Case");
    cmdCASE = GetCommandValue((unsigned char *)"Case");
    cmdCASE_ELSE = GetCommandValue((unsigned char *)"Case Else");
    cmdEND_SELECT = GetCommandValue((unsigned char *)"End Select");
    cmdSUB = GetCommandValue((unsigned char *)"Sub");
    cmdFUN = GetCommandValue((unsigned char *)"Function");
    cmdLOCAL = GetCommandValue((unsigned char *)"Local");
    cmdSTATIC = GetCommandValue((unsigned char *)"Static");
#ifdef rp2350
    cmdDIM = GetCommandValue((unsigned char *)"Dim");
    cmdCONST = GetCommandValue((unsigned char *)"Const");
#endif
    cmdENDSUB = GetCommandValue((unsigned char *)"End Sub");
    cmdENDFUNCTION = GetCommandValue((unsigned char *)"End Function");
    cmdDO = GetCommandValue((unsigned char *)"Do");
    cmdWHILE = GetCommandValue((unsigned char *)"While"); // (it was never set, and 0 is Call's)
    cmdFOR = GetCommandValue((unsigned char *)"For");
    cmdNEXT = GetCommandValue((unsigned char *)"Next");
    cmdIRET = GetCommandValue((unsigned char *)"IReturn");
    cmdCSUB = GetCommandValue((unsigned char *)"CSub");
    cmdComment = GetCommandValue((unsigned char *)"/*");
    cmdEndComment = GetCommandValue((unsigned char *)"*/");
#ifdef STRUCTENABLED
    cmdTYPE = GetCommandValue((unsigned char *)"Type");
    cmdEND_TYPE = GetCommandValue((unsigned char *)"End Type");
#endif
    SymInit();
    heapend = (uint32_t)&__heap_start + PICO_HEAP_SIZE;
#ifdef USE_THREADS
    StackFloor = heapend;
#endif
    stackwarn = heapend + 1024;
    //  SInt(CommandTableSize);
    //   SIntComma(TokenTableSize);
    //    SSPrintString("\r\n");
}
// the stack is in its last 1K above heapend: below heapend it has overflowed, otherwise
// the lowest is kept for a warning at the prompt (a check comes once per value or argument
// list, and the stack goes some hundreds of bytes deeper between two of them)
void __attribute__((noinline)) StackNearLimit(uint32_t stack)
{
    if (stack < StackFloor)
    {
        StackLow = 0;
        error("Stack overflow, at depth %, stack \\, heap \\", g_LocalIndex, (int64_t)stack, (int64_t)StackFloor);
    }
#ifdef USE_THREADS
    if (StackFloor != heapend)
        return; // a thread's own stack: the prompt's warning is about the main stack's (Thread.c)
#endif
    if (StackLow == 0 || stack < StackLow)
    {
        StackLow = stack;
        StackLowDepth = g_LocalIndex;
    }
}
// test the stack for overflow - this is a NULL function in the DOS version
static inline void TestStackOverflow(void)
{
    uint32_t stack;
    READ_STACK_POINTER(stack);
    if (stack < stackwarn)
        StackNearLimit(stack);
}
/********************************************************************************************************************************************
 Code associated with processing user defined subroutines and functions
********************************************************************************************************************************************/

// Scan through the program loaded in flash and build a table pointing to the definition of all user defined subroutines and functions.
// This pre processing speeds up the program when using defined subroutines and functions
// this routine also looks for embedded fonts and adds them to the font table
// Returns: 0 = success, 1 = error (error message in PreprogramErrMsg)
static int MIPS16 PrepareProgramWalk(int ErrAbort);
/* The font table has changed with the program.  A program's own DefineFont fonts
   go with it, but the program may have left one selected - it can stop on an
   error before it selects a built-in font again, and the error handler keeps
   that font for the prompt.  Fall back to the default font now, or the next
   SetFont fails with "Invalid font number" and the LOAD after it is lost.  The
   same number can also be another font now, a built-in the old program had
   replaced: SetFont takes the size of the one that is there.  'selected' is what
   the selected font's slot held before. */
static void MIPS16 FontsChanged(unsigned char *selected)
{
    if (FontTable[gui_font >> 4] == NULL)
        SetFont(Option.DefaultFont);
    else if (FontTable[gui_font >> 4] != selected)
        SetFont(gui_font);
    if (FontTable[PromptFont >> 4] == NULL)
        PromptFont = Option.DefaultFont;
}

uint32_t ProgramStamp; // which program the tables made here are of, and which time (LOAD CONTEXT, Commands.c)

// SymPreparing tells SymDamaged that a damaged image met here is to be
// discarded (error() clears it too, for an error that leaves through it)
int MIPS16 PrepareProgram(int ErrAbort)
{
    if (ErrAbort)
    { // a program starts: LOAD FONT's fonts were the last one's, or the prompt's
        LoadedFontFree();
        TTFDrop();
    }
    unsigned char *selected = FontTable[gui_font >> 4];
    SymPreparing = 1;
    int r = PrepareProgramWalk(ErrAbort);
    SymPreparing = 0;
    if (LoadedFont != NULL)
        FontTable[LOADFONT_NBR - 1] = LoadedFont; // the prompt: it was loaded over the program's DefineFont #8
#ifdef LOADER
    TTFBack(); // (and the TrueType ones)
#endif
    FontsChanged(selected);
    return r;
}
static int MIPS16 PrepareProgramWalk(int ErrAbort)
{
    int NbrFuncts;

#ifdef rp2350
    RBLive = 0; // a compiled stream is trusted only after RUN checks its stamp (see Stream.h)
#endif
    ProgramStamp = time_us_32() | 1;
    // Clear any previous error state
    PreprogramErrMsg[0] = 0;
    PreprogramErrLine = NULL;
    ProgramValid = 1;

    /* All of it: RAM RUN, FLASH RUN and their CHAINs come here without ClearProgram,
       and the last program's fonts must not reach this one, a built-in it replaced
       included.  PrepareProgramExt adds the fonts of the library and the program. */
    initFonts();

#ifdef STRUCTENABLED
    // Clear structure type definitions before parsing
    // IMPORTANT: When called from command prompt (not after ClearProgram/InitHeap),
    // memory may have been previously allocated but not freed. We must free it
    // to prevent memory leaks from repeated command line entries.
    StructTableFree();
#endif

    NbrFuncts = 0;
    CFunctionFlash = CFunctionLibrary = NULL;
    // the symbol tables of the library and the program (NULL if they are text)
    SymSetLibrary(LibPresent() ? LibMemory : NULL);
    SymSetProgram(ProgMemory);
    SymOffLine = SymFindOff(ProgMemory);
    SymBindInit();
#ifdef rp2350
    g_DeclaredGlobals = 0; // (counted by PrepareProgramExt)
#endif
    if (LibPresent())
    {
        NbrFuncts = PrepareProgramExt(LibMemory, 0, &CFunctionLibrary, ErrAbort);
        if (NbrFuncts < 0)
        {
            ProgramValid = 0;
            return 1; // Error occurred
        }
    }
    NbrFuncts = PrepareProgramExt(ProgMemory, NbrFuncts, &CFunctionFlash, ErrAbort);
    if (NbrFuncts < 0)
    {
        ProgramValid = 0;
        return 1; // Error occurred
    }

    // the index of every SUB, FUNCTION, CSUB and label by name (both chips), which
    // also finds a name defined twice
    if (NameIndexBuild(NbrFuncts, ErrAbort))
    {
        ProgramValid = 0;
        return 1;
    }
    /* Build the IF/ELSEIF/ELSE/ENDIF jump table.  Done unconditionally
     * (regardless of ErrAbort) so the runtime fast-path is available
     * whenever a valid program is prepared for execution.              */
    IfTableBuild();

    /* Phase A3: optionally validate that every T_NEWLINE skip byte
     * agrees with the actual line offset.  Off by default; enable by
     * setting g_verify_line_skip from the debugger or via a future
     * OPTION DEBUG command.                                            */
    /*    if (g_verify_line_skip)
        {
            if (Option.LIBRARY_FLASH_SIZE == MAX_PROG_SIZE && LibMemory)
                VerifyLineSkipBytes(LibMemory);
            VerifyLineSkipBytes(ProgMemory);
        }*/

    if (!ErrAbort)
        return 0;

#ifdef rp2350
    VarChunkReserve(g_DeclaredGlobals); // the declared globals' records, before any array (see MMBasic.h)
#endif
    RBPrepare(); // OPTION COMPILE: check the stream's stamp, and compile if the program changed
    return 0;
}

// This scans one area (main program or the library area) for user defined subroutines and functions.
// It is only used by PrepareProgram() above.
// Returns: count of subfuns on success, -1 on error (error message set in PreprogramErrMsg)
int MIPS16 PrepareProgramExt(unsigned char *p, int i, unsigned char **CFunPtr, int ErrAbort)
{
    unsigned int *cfp;
    /* Every region this is asked to scan - program memory, the library, a RAM
       slot - is MAX_PROG_SIZE long.  A corrupt image used to walk straight past
       the end of it: flash is memory mapped so every read succeeds, and the
       loops below only stop on a byte value, so a bad image could wander for
       megabytes and hang the interpreter before the prompt was reachable.
       Bound every walk to the region and stop rather than run away. */
    unsigned char *const plimit = p + MAX_PROG_SIZE;
#ifdef rp2350
    bool insub = false;
#endif
    while (*p != 0xff && p < plimit)
    {
        p = GetNextCommand(p, &CurrentLinePtr, NULL);
        if (*p == 0)
            break; // end of the program or module
        CommandToken tkn = commandtbl_at(p);
#ifdef rp2350
        // the globals declared, for VarChunkReserve: a DIM's and a STATIC's names
        // anywhere, a CONST's outside a SUB or FUNCTION (inside one they are locals)
        if (tkn == cmdDIM || tkn == cmdSTATIC || (tkn == cmdCONST && !insub))
            g_DeclaredGlobals += DeclaredNames(p);
        else if (tkn == cmdSUB || tkn == cmdFUN)
            insub = true;
        else if (tkn == cmdENDSUB || tkn == cmdENDFUNCTION)
            insub = false;
#endif
        if (tkn == cmdSUB || tkn == cmdFUN /*|| tkn == cmdCFUN*/ || tkn == cmdCSUB)
        { // found a SUB, FUN, CFUNCTION or CSUB token
            if (i >= MAXSUBFUN)
            {
                if (ErrAbort)
                {
                    SetPreprogramError("Too many subroutines and functions", CurrentLinePtr);
                    return -1;
                }
                continue;
            }
            subfun[i++] = p++; // save the address and step over the token
            p++;               // step past rest of command token
            skipspace(p);
            if (!isnamestartsym(*p))
            {
                if (ErrAbort)
                {
                    SetPreprogramError("Invalid identifier", CurrentLinePtr);
                    return -1;
                }
                i--;
                continue;
            }
            {
                // at most 31 characters, as for a variable
                const unsigned char *nv;
                int nl;
                NameView(p, &nv, &nl);
                if (nl >= MAXVARLEN)
                {
                    if (ErrAbort)
                    {
                        SetPreprogramError("Function name too long", CurrentLinePtr);
                        return -1;
                    }
                    i--;
                    continue;
                }
            }
        }
#ifdef STRUCTENABLED
        // Process TYPE definitions during preprocessing
        else if (tkn == cmdTYPE)
        {
            unsigned char *tp = p;
            unsigned char name[MAXVARLEN + 1];
            int namelen = 0;
            int j;
            struct s_structdef *sd;

            // Skip past TYPE token
            tp += sizeof(CommandToken);
            skipspace(tp);

            // Parse structure type name
            if (!isnamestartsym(*tp))
            {
                if (ErrAbort)
                {
                    SetPreprogramError("Invalid TYPE name", CurrentLinePtr);
                    return -1;
                }
                continue;
            }

            {
                const unsigned char *tn;
                int tnlen;
                tp = NameView(tp, &tn, &tnlen);
                while (namelen < tnlen && namelen < MAXVARLEN)
                {
                    name[namelen] = mytoupper(tn[namelen]);
                    namelen++;
                }
            }
            name[namelen] = 0;

            // Check for duplicate type name
            {
                int duplicate = 0;
                for (j = 0; j < g_structcnt; j++)
                {
                    if (g_structtbl[j] != NULL && strcmp((char *)name, (char *)g_structtbl[j]->name) == 0)
                    {
                        if (ErrAbort)
                        {
                            SetPreprogramError("TYPE already defined", CurrentLinePtr);
                            return -1;
                        }
                        duplicate = 1; // at the prompt: the definition already there stands
                        break;
                    }
                }
                if (duplicate)
                    continue;
            }

            // Check max types
            if (g_structcnt >= MAX_STRUCT_TYPES)
            {
                if (ErrAbort)
                {
                    SetPreprogramError("Too many structure types", CurrentLinePtr);
                    return -1;
                }
                continue;
            }

            // Belt and braces: free any existing allocation at this index
            // This should not normally happen as PrepareProgram clears the table,
            // but provides extra safety against memory leaks in edge cases
            if (g_structtbl[g_structcnt] != NULL)
            {
                FreeMemorySafe((void **)&g_structtbl[g_structcnt]);
            }

            // Allocate memory for this structure type definition
            g_structtbl[g_structcnt] = (struct s_structdef *)GetMemory(sizeof(struct s_structdef));
            sd = g_structtbl[g_structcnt];
            memset(sd, 0, sizeof(struct s_structdef));
            memcpy(sd->name, name, namelen + 1);
            sd->num_members = 0;
            sd->total_size = 0;

            // Now scan for members until END TYPE
            // We must manually scan lines since member definitions don't start with command tokens
            while (*p)
                p++; // skip to end of TYPE line (the zero byte)
            p++;     // step over the zero

            while (1)
            {
                unsigned char c;

                // Skip to start of next meaningful content
                c = *p;
                if (c == 0)
                {
                    if (ErrAbort)
                    {
                        SetPreprogramError("No matching END TYPE", CurrentLinePtr);
                        return -1;
                    }
                    break;
                }

                if (c == T_NEWLINE)
                {
                    CurrentLinePtr = p;
                    p += T_NEWLINE_HDR;
                    c = *p;
                }

                if (c == T_LINENBR)
                {
                    p += 3;
                    c = *p;
                }

                skipspace(p);
                c = *p;

                // Skip blank lines inside TYPE/END TYPE
                if (c == 0)
                {
                    p++; // step over the zero terminator
                    continue;
                }

                // Skip full-line comments inside TYPE/END TYPE
                if (c == '\'')
                {
                    while (*p)
                        p++; // move to end of the line
                    p++;     // step over the zero terminator
                    continue;
                }
                if (p[0] >= C_BASETOKEN && p[1] >= C_BASETOKEN)
                {
                    CommandToken commenttkn = commandtbl_decode(p);
                    if (commenttkn == GetCommandValue((unsigned char *)"Rem"))
                    {
                        while (*p)
                            p++; // move to end of the line
                        p++;     // step over the zero terminator
                        continue;
                    }
                }

                if (c == T_LABEL)
                {
                    p += p[1] + 2;
                    skipspace(p);
                    c = *p;
                }

                // Check if this is a command token (both bytes >= C_BASETOKEN)
                if (p[0] >= C_BASETOKEN && p[1] >= C_BASETOKEN)
                {
                    CommandToken membertkn = commandtbl_decode(p);

                    if (membertkn == cmdTYPE)
                    {
                        if (ErrAbort)
                        {
                            SetPreprogramError("Nested TYPE not allowed", CurrentLinePtr);
                            return -1;
                        }
                        break;
                    }

                    if (membertkn == cmdEND_TYPE)
                    {
                        // Validate structure has members
                        if (sd->num_members == 0)
                        {
                            if (ErrAbort)
                            {
                                SetPreprogramError("TYPE has no members", CurrentLinePtr);
                                return -1;
                            }
                        }
                        else
                        {
#ifdef STRUCTENABLED
                            // Pad the total size to the structure's natural alignment so array elements stay aligned
                            int align = GetStructAlignment(sd);
                            if (align > 1 && (sd->total_size % align) != 0)
                                sd->total_size = ((sd->total_size + align - 1) / align) * align;
#endif
                            g_structcnt++; // Finalize the structure
                        }
                        // Skip to end of END TYPE line
                        while (*p)
                            p++;
                        break;
                    }

                    // Some other command inside TYPE block - not allowed
                    if (ErrAbort)
                    {
                        SetPreprogramError("Invalid statement inside TYPE block", CurrentLinePtr);
                        return -1;
                    }
                    break;
                }

                // Not a command - should be a member definition
                // Parse the member definition
                const char *memberErr = ParseStructMember(p, sd);
                if (memberErr)
                {
                    if (ErrAbort)
                    {
                        SetPreprogramError(memberErr, CurrentLinePtr);
                        return -1;
                    }
                    break;
                }

                // Skip to end of this line
                while (*p)
                    p++;
                p++; // step over the zero
            }
        }
#endif
        while (*p && p < plimit)
            p++; // look for the zero marking the start of the next element
    }
    while (*p == 0 && p < plimit)
        p++;                                                        // the end of the program can have multiple zeros
    p++;                                                            // step over the terminating 0xff
    *CFunPtr = (unsigned char *)(((unsigned int)p + 0b11) & ~0b11); // CFunction flash (if it exists) starts on the next word address after the program in flash
    {
        // a symbol table (see Symbols.h) sits between the program and the CFunction records
        const symtab_t *st = (const symtab_t *)*CFunPtr;
        if ((unsigned char *)st + sizeof(symtab_t) <= plimit && st->magic == SYM_MAGIC &&
            st->textlen == (uint32_t)((unsigned char *)st - (plimit - MAX_PROG_SIZE)) && st->size < MAX_PROG_SIZE)
            *CFunPtr += st->size;
    }
    if (i < MAXSUBFUN)
        subfun[i] = NULL;
    CurrentLinePtr = NULL;
    // now, step through the CFunction area looking for fonts to add to the font table
    // Bit 7 on the last address byte is used to identify a font.
    {
        unsigned int *const cfplimit = (unsigned int *)plimit;
        cfp = (unsigned int *)*CFunPtr; // read as the unsigned char * it is: through an unsigned int ** the
                                        // compiler may reuse the value from before the symbol table was skipped
        while (cfp < cfplimit && *cfp != 0xffffffff)
        {
            unsigned int words;
            if (*cfp & 0x80000000)
            {
                if (cfp + 2 < cfplimit)
                    FontTable[*cfp & (FONT_TABLE_SIZE - 1)] = (unsigned char *)(cfp + 2);
            }
            cfp++;
            if (cfp >= cfplimit)
                break;
            /* One rubbish size word used to send this anywhere; and a size in
               the last few counts of the range wraps to zero words, which is an
               endless loop.  Neither can leave the region now. */
            words = (*cfp + 4) / sizeof(unsigned int);
            if (words == 0 || words > (unsigned int)(cfplimit - cfp))
                break;
            cfp += words;
        }
    }
    return i;
}
/********************************************************************************************************************************************
 take an input line and turn it into a line with tokens suitable saving into memory
********************************************************************************************************************************************/

// take an input string in inpbuf[] and copy it to tknbuf[] and:
//  - convert the line number to a binary number
//  - convert a label to the token format
//  - convert keywords to tokens
//  - convert the colon to a zero char
// the result in tknbuf[] is terminated with MMFLOAT zero chars
//  if the arg console is true then do not add a line number
// a line whose tokenised form will not fit in tknbuf (with its three terminating
// zeros) is refused rather than written over the variables that follow tknbuf:
// from the console that is the error "Line is too long"; otherwise tokenise returns
// 1 and leaves the error to the caller, which may have a flash write to close first.
// A line that breaks a rule of the language as it is read (REFUSE: the /* rules) is
// refused the same way, with the reason in tokenise_refusal for the caller's error

#define TKNPUT(c)                          \
    do                                     \
    {                                      \
        if (op >= tknbuf + STRINGSIZE - 3) \
            goto toolong;                  \
        *op++ = (c);                       \
    } while (0)
#define REFUSE(msg)                \
    do                             \
    {                              \
        if (console)               \
            error(msg);            \
        tokenise_refusal = (msg);  \
        goto toolong;              \
    } while (0)

// A command's name as a variable's (#149): at the start of a statement NAME = x (and NAME$, NAME% or NAME! = x) is an
// assignment, so a program that used the name before the command came still runs. tokenise() leaves the name as text
// and the line runs as any assignment does; nothing changes at run time. Not where the name is a keyword, an operator
// or a function as well (FOR, GOTO, TIMER, DATE$: the variable could not be read back), nor, without a type letter,
// where NAME = is the command's own (FLAGS = n; CASE = 5, CASE's operator; RUN and DATA, whose argument is text); a
// REM is always a REM. An array only with its type letter (BOX%(1) = 5): without one IF (x) = y THEN, PRINT (a) = b
// and the like are the commands. LetNeeded() has the same rules.
static int CmdNameVar(int i, int typed)
{
    const unsigned char *c = commandtbl[i].name;
    static const char *const own[] = {"Rem", "Flags", "Case", "Run", "Data"};
    for (int k = 0; k < (typed ? 1 : (int)(sizeof(own) / sizeof(own[0]))); k++)
        if (str_equal(c, (const unsigned char *)own[k]))
            return false;
    for (int k = 0; k < TokenTableSize - 1; k++)
        if (str_equal(c, tokentbl[k].name))
            return false;
    return true;
}

// The listing leaves LET out, but not where what follows would be read back as a command: LET box(1) = 5,
// LET data = 5. p is after the LET, in the stored program
int MIPS16 LetNeeded(const unsigned char *p)
{
    unsigned char name[MAXVARLEN + 1];
    int n = 0;
    while (*p == ' ')
        p++;
    if (issymbol(*p))
    {
        n = SymExpand(name, p, symbolsize(*p), MAXVARLEN);
        p += symbolsize(*p);
    }
    else
        while (n < MAXVARLEN && isnamechar(*p))
            name[n++] = *p++;
    if (n <= 0)
        return false;
    name[n] = 0;
    int typed = (*p == '$' || *p == '%' || *p == '!');
    if (typed)
        p++;
    while (*p == ' ')
        p++;
    for (int i = 0; i < CommandTableSize - 1; i++)
        if (str_equal(name, commandtbl[i].name))
            return (*p == '(' && !typed) || !CmdNameVar(i, typed);
    // (DEVICE's other name, and the only command with the bracket in its name that is not a function as well)
    return *p == '(' && !typed && (str_equal(name, (const unsigned char *)"Bitbang") || str_equal(name, (const unsigned char *)"LMid"));
}

int MIPS16 tokenise(int console)
{
    unsigned char *p, *op, *tp;
    int i = 0;
    int firstnonwhite;
    int labelvalid;
    // symbols: names in a program being saved become symbols (see Symbols.h),
    // except in DATA statements, CSUB and DefineFont blocks, and &H/&O/&B numbers
    static int tkDATA = -1, tkDEFINEFONT, tkENDCSUB, tkENDDEFINEFONT, tkSCHANGE, tkTOPBOTTOM, tkTILDE, tkMOV;
    int symbols = !console && SymMode != SYM_OFF;
    int symrawstmt = false; // this statement is DATA: its names stay text
    int symrawnext = false; // the next name is the letter that selects a rewritten function's action
    int stmtcmd = -1;       // the command of this statement, as an index into commandtbl
    if (tkDATA < 0)
    {
        tkDATA = GetCommandValue((unsigned char *)"Data");
        tkDEFINEFONT = GetCommandValue((unsigned char *)"DefineFont");
        tkENDCSUB = GetCommandValue((unsigned char *)"End CSub");
        tkENDDEFINEFONT = GetCommandValue((unsigned char *)"End DefineFont");
        tkSCHANGE = GetTokenValue((unsigned char *)"SChange$(");
        tkTOPBOTTOM = GetTokenValue((unsigned char *)"TopBottom(");
        tkTILDE = GetTokenValue((unsigned char *)"~(");
        tkMOV = GetCommandValue((unsigned char *)"Mov");
    }

    tokenise_refusal = NULL;
    // first, make sure that only printable characters are in the line
    p = inpbuf;
    while (*p)
    {
        *p = *p & 0x7f;
        if (*p < ' ' || *p == 0x7f)
            *p = ' ';
        p++;
    }
    tp = inpbuf;
    skipspace(tp);
    if (mytoupper(tp[0]) == 'H' && mytoupper(tp[1]) == 'E' && mytoupper(tp[2]) == 'L' && mytoupper(tp[3]) == 'P' && tp[4] == ' ')
    {
        unsigned char *q = &tp[5];
        skipspace(q);
        if (*q != '"' && *q != '=' && strlen((char *)inpbuf) < MAXSTRLEN) // (help = 5 is a variable's; there must be room for the quote)
        {
            int end = strlen((char *)q);
            memmove(&q[1], q, strlen((char *)q));
            *q = '"';
            q[end + 1] = 0;
        }
    }
    if (mytoupper(tp[0]) == 'R' && mytoupper(tp[1]) == 'E' && mytoupper(tp[2]) == 'M' && tp[3] == ' ')
        i = 1;
    if (multi == false && i == false)
    {
        int i = 0;
        str_replace_toolong = 0;
        while (i < MMEND)
        {
            char buff[] = "~( )";
            buff[2] = i + 'A';
            STR_REPLACE((char *)inpbuf, overlaid_functions[i], buff, false);
            i++;
        }
        STR_REPLACE((char *)inpbuf, "MM.INFO$", "MM.INFO", 0);
        STR_REPLACE((char *)inpbuf, "=>", ">=", 3);
        STR_REPLACE((char *)inpbuf, "=<", "<=", 3);
        STR_REPLACE((char *)inpbuf, "SPRITE MEMORY", "BLIT MEMORY", 0);
        STR_REPLACE((char *)inpbuf, "PEEK(BYTE", "PEEK(INT8", 0);
        STR_REPLACE((char *)inpbuf, "BIN$(", "BASE$(2,", 6);
        STR_REPLACE((char *)inpbuf, "OCT$(", "BASE$(8,", 6);
        STR_REPLACE((char *)inpbuf, "HEX$(", "BASE$(16,", 6);
        STR_REPLACE((char *)inpbuf, "LCASE$(", "SCHANGE$(L,", 6);
        STR_REPLACE((char *)inpbuf, "UCASE$(", "SCHANGE$(U,", 6);
        STR_REPLACE((char *)inpbuf, "MIN(", "TOPBOTTOM(I,", 6);
        STR_REPLACE((char *)inpbuf, "MAX(", "TOPBOTTOM(A,", 6);
        STR_REPLACE((char *)inpbuf, "LEFT$(", "SCHANGE$(E,", 6);
        STR_REPLACE((char *)inpbuf, "RIGHT$(", "SCHANGE$(R,", 6);
        STR_REPLACE((char *)inpbuf, "EOF(", "EOFLOCLOF(1,", 6); // (a digit: no symbol is made of it)
        STR_REPLACE((char *)inpbuf, "LOC(", "EOFLOCLOF(2,", 6);
        STR_REPLACE((char *)inpbuf, "LOF(", "EOFLOCLOF(3,", 6);
#ifdef RAYCASTER
        STR_REPLACE((char *)inpbuf, "RAY(", "SPRITE(RAY,", 6); // (sprite( is given its arguments spelt out)
#endif
        if (str_replace_toolong)
            goto toolong; // a rewrite (MIN( to TOPBOTTOM(I, say) would not fit the line
    }
    // setup the input and output buffers
    p = inpbuf;
    op = tknbuf;
    if (!console)
    {
        *op++ = T_NEWLINE;
        *op++ = T_NEWLINE_SKIP_NONE; // Phase A1: skip-byte placeholder (non-zero so empty lines aren't truncated by per-line writers that stop at two consecutive zero bytes)
    }

    // get the line number if it exists
    tp = p;
    skipspace(tp);
    for (i = 0; i < 8; i++)
        if (!isxdigit(tp[i]))
            break; // test if this is eight hex digits
    if (IsDigitinline(*tp) && i < 8)
    { // if it a digit and not an 8 digit hex number (ie, it is CFUNCTION data) then try for a line number
        i = strtol((char *)tp, (char **)&tp, 10);
        if (!console && i > 0 && i <= MAXLINENBR)
        {
            *op++ = T_LINENBR;
            *op++ = (i >> 8);
            *op++ = (i & 0xff);
        }
#ifdef CALCPROMPT
        if (!console)
            p = tp;
#else
        p = tp;
#endif
    }

    // process the rest of the line
    unsigned char *firstop = op; // where the statements start, after any line number
    firstnonwhite = true;
    labelvalid = true;
    tp = p;
    skipspace(tp);
    // /* and */ are commands: the first thing on a line, with a space or the end of the line after them (the
    // manual). A line that breaks that is refused here, as it is read, so nothing later has to make sense of it:
    // /*word ran as an expression, and */word ended a block here but never when the program ran. Inside a block
    // only */ is a command; a /* there is comment text.
    if (((tp[0] == '/' && tp[1] == '*' && !multi) || (tp[0] == '*' && tp[1] == '/')) && tp[2] != ' ' && tp[2] != 0)
        REFUSE("/* and */ must be followed by a space or end of line"); // (error() here left a half-written slot)
    if (*tp == '.')
    {
        if (!strncasecmp((char *)tp, ".SIDE SET ", 10) ||
            !strncasecmp((char *)tp, ".END PROGRAM", 12) ||
            !strncasecmp((char *)tp, ".WRAP", 4) ||
            !strncasecmp((char *)tp, ".LINE ", 5) ||
            !strncasecmp((char *)tp, ".PROGRAM ", 9) ||
            !strncasecmp((char *)tp, ".LABEL ", 6))
            *tp = '_';
    }

    while (*p)
    {
        if (*p == '*' && p[1] == '/')
        {
            multi = false;
        }
        // just copy a space
        if (*p == ' ')
        {
            TKNPUT(*p++);
            continue;
        }

        // first look for quoted text and copy it across
        // this will also accept a string without the closing quote and it will add the quote in
        if (*p == '"')
        {
            do
            {
                TKNPUT(*p++);
            } while (*p != '"' && *p);
            TKNPUT('"');
            if (*p == '"')
                p++;
            continue;
        }

        // copy anything after a comment (')
        if (*p == '\'' || multi == true)
        {
            do
            {
                TKNPUT(*p++);
            } while (*p);
            continue;
        }

        // the :: of the PIO's MOV (mov x, ::y takes the bits in reverse) is part of the instruction. No statement
        // ends at a comma, so nothing that means two separators is taken for it: mov x, y :: print z is as it was
        if (*p == ':' && p[1] == ':' && stmtcmd == tkMOV)
        {
            tp = op;
            while (tp > tknbuf && tp[-1] == ' ')
                tp--;
            if (tp > tknbuf && tp[-1] == ',')
            {
                TKNPUT(*p++);
                TKNPUT(*p++);
                continue;
            }
        }

        // check for multiline separator (colon) and replace with a zero char
        if (*p == ':')
        {
            stmtcmd = -1;
            TKNPUT(0);
            p++;
            while (*p == ':')
            { // insert a space between consecutive colons
                TKNPUT(' ');
                TKNPUT(0);
                p++;
            }
            firstnonwhite = true;
            symrawstmt = false;
            continue;
        }

        // a structure member after an array element, eg a(1).x - the dot is
        // copied on its own so that the member is read as a name (and not
        // as part of a number when it starts with E)
        if (*p == '.' && op > tknbuf && op[-1] == ')' && isnamestart(p[1]))
        {
            TKNPUT(*p++);
            firstnonwhite = false;
            continue;
        }

        // not whitespace or string or comment  - try a number
#ifdef CALCPROMPT
        // Implied CALC in console mode: inject token when line starts with a numeric expression
        if (firstnonwhite && console && (IsDigitinline(*p) || *p == '(' || (*p == '.' && IsDigitinline(p[1]))))
        {
            unsigned short tkn = GetCommandValue((unsigned char *)"Calc");
            TKNPUT((tkn & 0x7f) + C_BASETOKEN);
            TKNPUT((tkn >> 7) + C_BASETOKEN);
            firstnonwhite = false;
        }
        // Implied CALC with implicit MM.ANSWER as left operand: line starts with a binary operator
        else if (firstnonwhite && console && (*p == '+' || *p == '-' || *p == '*' || *p == '/' || *p == '\\' || *p == '^' || *p == '<' || *p == '>'))
        {
            unsigned short tkn = GetCommandValue((unsigned char *)"Calc");
            TKNPUT((tkn & 0x7f) + C_BASETOKEN);
            TKNPUT((tkn >> 7) + C_BASETOKEN);
            // emit "MM.ANSWER" as raw chars — getvalue reads it as a variable reference
            if (op + 9 > tknbuf + STRINGSIZE - 3)
                goto toolong;
            memcpy(op, "MM.ANSWER", 9);
            op += 9;
            firstnonwhite = false;
        }
#endif
        if (IsDigitinline(*p) || *p == '.')
        { // valid chars at the start of a number
            while (IsDigitinline(*p) || *p == '.' || *p == 'E' || *p == 'e')
                if (*p == 'E' || *p == 'e')
                {                 // check for '+' or '-' as part of the exponent
                    TKNPUT(*p++); // copy the number
                    if (*p == '+' || *p == '-')
                    {                 // BUGFIX by Gerard Sexton
                        TKNPUT(*p++); // copy the '+' or '-'
                    }
                }
                else
                {
                    TKNPUT(*p++); // copy the number
                }
            firstnonwhite = false;
            continue;
        }

        // not whitespace or string or comment or number - see if we can find a label or a token identifier
        if (firstnonwhite)
        { // first entry on the line must be a command
            // these variables are only used in the search for a command code
            unsigned char *tp2, *match_p = NULL, *cmdstart = p;
            int match_i = -1, match_l = 0;
            // first test if it is a print shortcut char (?) - this needs special treatment
            if (*p == '?')
            {
                match_i = GetCommandValue((unsigned char *)"Print");
                if (*++p == ' ')
                    p++; // eat a trailing space
                match_p = p;
            }
            else if ((tp2 = checkstring(p, (unsigned char *)"BITBANG")) != NULL)
            {
                match_i = GetCommandValue((unsigned char *)"Device");
                match_p = p = tp2;
            }
            else
            {
                // now try for a command in the command table
                // this works by scanning the entire table looking for the match with the longest command name
                // this is needed because we need to differentiate between END and END SUB for example.
                // without looking for the longest match we might think that we have a match when we found just END.
                for (i = 0; i < CommandTableSize - 1; i++)
                {
                    tp2 = p;
                    tp = commandtbl[i].name;
                    while (mytoupper(*tp2) == mytoupper(*tp) && *tp != 0)
                    {
                        if (*tp == ' ')
                            skipspace(tp2); // eat up any extra spaces between keywords
                        else
                            tp2++;
                        tp++;
                        if (*tp == '(')
                            skipspace(tp2); // eat up space between a keyword and bracket
                    }
                    // we have a match
                    if (*tp == 0 && (!isnamechar(*tp2) || (commandtbl[i].type & T_FUN)))
                    {
                        if (*(tp - 1) != '(' && isnamechar(*tp2))
                            continue; // skip if not the function
                        // save the details if it is the longest command found so far
                        if (strlen((char *)commandtbl[i].name) > match_l)
                        {
                            match_p = tp2;
                            match_l = strlen((char *)commandtbl[i].name);
                            match_i = i;
                        }
                    }
                }
            }

            // flash = 1, out% = 0, box%(1) = 5: a variable called after a command (CmdNameVar)
            if (match_i > -1 && isnamestart(*cmdstart))
            {
                unsigned char *q = match_p;
                int typed = (*q == '$' || *q == '%' || *q == '!');
                if (typed)
                {
                    q++;
                    skipspace(q);
                    if (*q == '(')
                    { // an array's element: to its closing bracket, not counting those in a string
                        int depth = 0;
                        bool quoted = false;
                        do
                        {
                            if (*q == '"')
                                quoted = !quoted;
                            else if (!quoted && *q == '(')
                                depth++;
                            else if (!quoted && *q == ')')
                                depth--;
                            q++;
                        } while (*q && depth);
                    }
                }
                skipspace(q);
                if (*q == '=' && CmdNameVar(match_i, typed))
                {
                    match_i = -1;
                    p = cmdstart; // the name is copied as text, as any variable's
                }
            }

            if (match_i > -1)
            {
                // we have found a command
                stmtcmd = match_i;
                if (match_i == cmdComment || match_i == cmdEndComment)
                { // the manual: /* and */ are the first thing on their line, and there is no /* in a SUB or
                  // FUNCTION. After THEN, ELSE, a colon or a label a /* opened a block as the line was read,
                  // but the block was skipped only if the /* ran: after IF 0 THEN /* its lines ran as raw
                  // text ("Unknown command")
                    unsigned char *q = firstop;
                    while (q < op && *q == ' ')
                        q++;
                    if (q < op)
                        REFUSE("/* and */ must be at the start of a line");
                    if (match_i == cmdComment && tokenise_insub && !console)
                        REFUSE("/* cannot be used inside a SUB or FUNCTION");
                }
                if (!console && (match_i == cmdSUB || match_i == cmdFUN))
                    tokenise_insub = true;
                else if (!console && (match_i == cmdENDSUB || match_i == cmdENDFUNCTION))
                    tokenise_insub = false;
                //                *op++ = match_i + C_BASETOKEN;                      // insert the token found
                TKNPUT((match_i & 0x7f) + C_BASETOKEN);
                TKNPUT((match_i >> 7) + C_BASETOKEN); // tokens can be 14-bit
                p = match_p;                          // step over the command in the source
                if (isalpha(*(p - 1)) && *p == ' ')
                    p++;                                                // if the command is followed by a space skip over it
                if (match_i == GetCommandValue((unsigned char *)"Rem")) // check if it is a REM command
                    while (*p)
                        TKNPUT(*p++); // and in that case just copy everything
                firstnonwhite = false;
                labelvalid = false; // we do not want any labels after this
                if (symbols)
                {
                    if (match_i == tkDATA)
                        symrawstmt = true;
                    else if (match_i == cmdCSUB || match_i == tkDEFINEFONT)
                        SymRawBlock = true; // the declaration and the hex that follows stay text
                    else if (match_i == tkENDCSUB || match_i == tkENDDEFINEFONT)
                        SymRawBlock = false;
                }
                if (match_i == GetCommandValue((unsigned char *)"/*"))
                {
                    multi = true;
                }
                if (match_i == GetCommandValue((unsigned char *)"*/"))
                    multi = false;
                if (match_i == GetCommandValue((unsigned char *)"OPTION") || match_i == GetCommandValue((unsigned char *)"CONFIGURE"))
                {
                    STR_REPLACE((char *)inpbuf, "GAME*MITE", "GAMEMITE", false);
                    STR_REPLACE((char *)inpbuf, "PICO-RESTOUCH-LCD-3.5", "PICORESTOUCHLCD3.5", false);
                    STR_REPLACE((char *)inpbuf, "PICO-RESTOUCH-LCD-2.8", "PICORESTOUCHLCD2.8", false);
                    STR_REPLACE((char *)inpbuf, "RP2040-LCD-1.28", "RP2040LCD1.28", false);
                    STR_REPLACE((char *)inpbuf, "RP2040-LCD-0.96", "RP2040LCD0.96", false);
                    STR_REPLACE((char *)inpbuf, "RP2040-GEEK", "RP2040GEEK", false);
                    STR_REPLACE((char *)inpbuf, "PICOGAME 4-PWM", "PICOGAME 4PWM", false);
                    STR_REPLACE((char *)inpbuf, "OLIMEX USB", "OLIMEXUSB", false);
                }
                continue;
            }

            // next test if it is a label
            if (labelvalid && isnamestart(*p))
            {
                for (i = 0, tp = p + 1; i < MAXVARLEN - 2; i++, tp++) // at most 31 characters
                    if (!isnamechar(*tp))
                        break; // search for the first invalid char
                if (*tp == ':')
                {                       // Yes !!  It is a label
                    labelvalid = false; // we do not want any more labels
                    TKNPUT(T_LABEL);    // insert the token
                    TKNPUT(tp - p);     // insert the length of the label
                    for (i = tp - p; i > 0; i--)
                        TKNPUT(*p++); // copy the label
                    p++;              // step over the terminating colon
                    continue;
                }
            }
#ifdef CALCPROMPT
            // In console mode, scan the token table so function names like Exp( at line-start
            // get tokenised as function tokens rather than falling through as raw variable names.
            if (console && match_i == -1)
            {
                unsigned char *tscan;
                int icalc;
                for (icalc = 0; icalc < TokenTableSize - 1; icalc++)
                {
                    tscan = p;
                    tp = tokentbl[icalc].name;
                    while (mytoupper(*tscan) == mytoupper(*tp) && *tp != 0)
                    {
                        tp++;
                        tscan++;
                        if (*tp == '(')
                            skipspace(tscan);
                    }
                    if (*tp == 0 && (!isnameend(*(tp - 1)) || !isnamechar(*tscan)))
                        break;
                }
                if (icalc != TokenTableSize - 1)
                {
                    unsigned short calc_tkn = GetCommandValue((unsigned char *)"Calc");
                    TKNPUT((calc_tkn & 0x7f) + C_BASETOKEN);
                    TKNPUT((calc_tkn >> 7) + C_BASETOKEN);
                    TKNPUT(icalc + C_BASETOKEN);
                    p = tscan;
                    firstnonwhite = false;
                    continue;
                }
            }
#endif
        }
        else
        {
            // check to see if it is a function or keyword
            unsigned char *tp2 = NULL;
            for (i = 0; i < TokenTableSize - 1; i++)
            {
                tp2 = p;
                tp = tokentbl[i].name;
                // check this entry
                while (mytoupper(*tp2) == mytoupper(*tp) && *tp != 0)
                {
                    tp++;
                    tp2++;
                    if (*tp == '(')
                        skipspace(tp2);
                }
                if (*tp == 0 && (!isnameend(*(tp - 1)) || !isnamechar(*tp2)))
                    break;
            }
            if (i != TokenTableSize - 1)
            {
                // we have a  match
                i += C_BASETOKEN;
                TKNPUT(i); // insert the token found
                p = tp2;   // and step over it in the source text
                // LCASE$( MAX( MM.HRES etc are rewritten as SChange$(L, TopBottom(A, ~(A) ...:
                // the letter that follows selects the action and is read as a character
                symrawnext = (i == tkSCHANGE || i == tkTOPBOTTOM || i == tkTILDE);
                if (i == tokenTHEN || i == tokenELSE)
                    firstnonwhite = true; // a command is valid after a THEN or ELSE
                else
                    firstnonwhite = false;
                continue;
            }
        }

        // not whitespace or string or comment or token identifier or number
        // try for a variable name which could be a user defined subroutine or an implied let
        if (isnamestart(*p))
        { // valid chars at the start of a variable name
            if (firstnonwhite)
            {                          // first entry on the line?
                tp = skipvar(p, true); // find the char after the variable
                skipspace(tp);
                if (*tp == '=')
                {
                    unsigned short tkn = GetCommandValue((unsigned char *)"Let"); // is it an implied let?
                    TKNPUT((tkn & 0x7f) + C_BASETOKEN);
                    TKNPUT((tkn >> 7) + C_BASETOKEN); // tokens can be 14-bit
                }
#ifdef CALCPROMPT
                else if (console && (*tp == '+' || *tp == '-' ||
                                     *tp == '*' || *tp == '/' || *tp == '\\' ||
                                     *tp == '^' || *tp == '<' || *tp == '>' ||
                                     isalpha(*tp)) &&
                         FindSubFun(p, 0) < 0) // (a SUB is called: show a, b and show -1, b are no expressions)
                {
                    // Implied CALC: identifier followed by an operator (symbol or text op like AND/OR/MOD)
                    unsigned short tkn = GetCommandValue((unsigned char *)"Calc");
                    TKNPUT((tkn & 0x7f) + C_BASETOKEN);
                    TKNPUT((tkn >> 7) + C_BASETOKEN);
                }
#endif
            }
            if (symbols && !symrawstmt && !SymRawBlock && !symrawnext && !(op > tknbuf && op[-1] == '&'))
            {
                tp = p;
                while (isnamechar(*tp))
                    tp++;
                if (op + (tp - p > 3 ? tp - p : 3) > tknbuf + STRINGSIZE - 3)
                    goto toolong;            // a symbol is at most 3 bytes, the text tp - p
                op = SymName(op, p, tp - p); // the name as a symbol (or text if it cannot be one)
                p = tp;
            }
            else
                while (isnamechar(*p))
                    TKNPUT(*p++); // copy the variable name
            symrawnext = false;
            firstnonwhite = false;
            labelvalid = false; // we do not want any labels after this
            continue;
        }

        // special case where the character to copy is an opening parenthesis
        // we search back to see if the previous non space char was the end of an identifier and, if it is, we remove any spaces following the identifier
        // this enables the programmer to put spaces after a function name or array identifier without causing a confusing error
        if (*p == '(')
        {
            tp = op - 1;
            if (*tp == ' ')
            {
                while (*tp == ' ')
                    tp--;
                if (isnameend(*tp))
                    op = tp + 1;
            }
        }

        // something else, so just copy the one character
        TKNPUT(*p++);
        labelvalid = false; // we do not want any labels after this
        firstnonwhite = false;
    }
    // end of loop, trim any trailing blanks (but not part of a line number)
    while (*(op - 1) == ' ' && op > tknbuf + 3)
        *--op = 0;
    // make sure that it is terminated properly
    *op++ = 0;
    *op++ = 0;
    *op++ = 0; // terminate with  zero chars

    // Phase A2: populate the skip byte after T_NEWLINE with the in-flash
    // line length (bytes from the T_NEWLINE to the start of the next line).
    // For !console, tknbuf[0] = T_NEWLINE and tknbuf[1] = skip byte.
    // The flash/RAM writers copy until two consecutive zero bytes are seen,
    // then write one extra terminating 0.  We must therefore measure the
    // in-flash length from the position of the FIRST 0,0 pair in tknbuf
    // rather than from op: a line ending with a `:` separator (or any
    // construct that emits a trailing 0 byte) creates an embedded 0,0
    // before the three zeros we appended, and the writer stops there.
    // Encoding: 3..0xFD = exact offset to next T_NEWLINE; 0xFE = unknown
    // (too long).  Values 0 and 0xFF are reserved (0 would prematurely
    // terminate the per-line copy loop; 0xFF resembles erased flash).
    if (!console)
    {
        unsigned char *q = tknbuf;
        unsigned char *end = op - 1; // last appended zero
        while (q < end && !(q[0] == 0 && q[1] == 0))
            q++;
        size_t flash_len = (size_t)(q - tknbuf) + 1; // +1 for the terminator
        if (flash_len >= 3 && flash_len <= 0xFD)
            tknbuf[1] = (unsigned char)flash_len;
        else
            tknbuf[1] = T_NEWLINE_SKIP_NONE;
    }
    return 0;

toolong:
    tknbuf[0] = tknbuf[1] = tknbuf[2] = 0; // nothing half-tokenised is left to run or save
    if (console)
        error("Line is too long");
    return 1;
}
#undef TKNPUT

int CheckEmpty(char *p)
{
    int emptyarray = 0;
    char *pp = strchr((char *)p, '(');
    if (pp == NULL)
        return 0; // an address: an expression with no '(' (PEEK(...)'s is its token) - the scan below went from NULL into the boot ROM (issue #116)
    pp++;
    skipspace(pp);
    if (*pp == ')')
        emptyarray = 1;
    while (*(++pp))
    {
        if (*pp == '(')
            return 1; // can't be a function call with an implied opening
        if (*pp == ')')
            return 0; // closing bracket without open so much be implied in a function call e.g. PEEK(
    }
    return emptyarray;
}

// Lightweight strtod for BASIC numeric literals only (digits, '.', 'E'/'e', '+'/'-')
// Runs from RAM to avoid XIP cache thrashing on RP2040
static double __not_in_flash_func(fast_strtod)(const char *s)
{
    double result = 0.0;
    double frac = 0.0;
    double frac_div = 1.0;
    int sign = 1;
    int in_frac = 0;

    // optional sign
    if (*s == '-')
    {
        sign = -1;
        s++;
    }
    else if (*s == '+')
    {
        s++;
    }

    // integer and fractional digits
    while (*s)
    {
        if (*s >= '0' && *s <= '9')
        {
            if (in_frac)
            {
                frac_div *= 10.0;
                frac += (*s - '0') / frac_div;
            }
            else
            {
                result = result * 10.0 + (*s - '0');
            }
        }
        else if (*s == '.' && !in_frac)
        {
            in_frac = 1;
        }
        else if (*s == 'e' || *s == 'E')
        {
            s++;
            int exp_sign = 1;
            int exp = 0;
            if (*s == '-')
            {
                exp_sign = -1;
                s++;
            }
            else if (*s == '+')
            {
                s++;
            }
            while (*s >= '0' && *s <= '9')
                exp = exp * 10 + (*s++ - '0');
            // apply exponent
            double pow10 = 1.0;
            for (int i = 0; i < exp; i++)
                pow10 *= 10.0;
            if (exp_sign > 0)
                return sign * (result + frac) * pow10;
            else
                return sign * (result + frac) / pow10;
        }
        else
        {
            break;
        }
        s++;
    }
    return sign * (result + frac);
}

// run a program
// this will continuously execute a program until the end (marked by TWO zero chars)
// the argument p must point to the first line to be executed
/* ON ERROR SKIP's count is used up by the statements of the ExecuteProgram
   that ran it, not by those of a FUNCTION one of them calls (its body runs in
   an ExecuteProgram of its own, one deeper): issue 34.  A SUB's body runs in
   its caller's loop, so its statements count, as before.  ExecDepth is the
   current depth (0 at the prompt), ErrorSkipDepth the depth the count is
   used up at. */
int ExecDepth, ErrorSkipDepth;
void __not_in_flash_func(ExecuteProgram)(unsigned char *p)
{
    int i;                     // (every byte here is one a level of FUNCTION recursion)
    int SaveLevels = SkipLevels;
    int MyDepth = ++ExecDepth; // (an error skipped to this loop comes back to it)
    jmp_buf SaveErrNext;
    uint32_t SaveCall = DefinedSubFunMem; // the call this body (a FUNCTION's) is an argument of: an error skipped in the
    DefinedSubFunMem = 0;                 // body does not undo it
    SkipLevels = -1;
    unsigned char *line_start = NULL;              // start of current line (T_NEWLINE byte) - Phase B
    memcpy(SaveErrNext, ErrNext, sizeof(jmp_buf)); // we call ExecuteProgram() recursively so we need to store/restore old jump buffer between calls
    skipspace(p);                                  // just in case, skip any whitespace

    // An error under ON ERROR SKIP or IGNORE comes back here from any statement of this loop, compiled or not. It is
    // set once, for as long as this loop lives, and not by each statement: ON ERROR can be given by a FUNCTION in a
    // statement which began without it, and an error can come after a statement, from the checks below
    if (setjmp(ErrNext) != 0)
    {
        if (ContextOut)
            ContextBack(); // (the error was in EDIT FILE, which had the variables saved)
        if (SkipLevels != -1)
        {
            g_LocalIndex = SkipLevels & 0xFFFF; // restore so that we can clean up any memory leaks
            gosubindex = SkipLevels >> 16;      // (a call the statement had begun is over)
        }
        ExecDepth = MyDepth; // (the error may have come from a deeper call)
        ClearTempMemory();
        line_start = NULL; // (changed since the setjmp)
        goto tail;         // the statement counts as run
    }
    while (1)
    {
        if (RBLive && RBInImage(p))
        { // OPTION COMPILE: carry on in the compiled stream, back here where it cannot (see Stream.h)
            SkipLevels = -1;
            p = RunStream(p);
            if ((p[0] == 0 && p[1] == 0) || (p[0] == 0xff && p[1] == 0xff))
                break;
        }
        if (*p == 0)
            p++; // step over the zero byte marking the beginning of a new element
        if (*p == T_NEWLINE)
        {
            line_start = p;                // Phase B: remember line start for fast comment-line skip
            CurrentLinePtr = p;            // and pointer to the line for error reporting
            TraceBuff[TraceBuffIndex] = p; // used by TRACE LIST
            if (++TraceBuffIndex >= TRACE_BUFF_SIZE)
                TraceBuffIndex = 0;
            if (TraceOn && p > ProgMemory && p < ProgMemory + MAX_PROG_SIZE)
            {
                inpbuf[0] = '[';
                IntToStr((char *)inpbuf + 1, CountLines(p), 10);
                strcat((char *)inpbuf, "]");
                MMPrintString((char *)inpbuf);
                uSec(1000);
            }
            p += T_NEWLINE_HDR; // step over T_NEWLINE + skip byte
        }
        if (*p == T_LINENBR)
            p += 3;   // and step over the number
        skipspace(p); // and skip any trailing white space
        if (p[0] == T_LABEL)
        {                  // got a label
            p += p[1] + 2; // skip over the label
            skipspace(p);  // and any following spaces
        }

        if (*p)
        { // if p is pointing to a command
            if (*p == '\'')
            {
                // Phase B: comment-line fast path.  If the skip byte is a
                // valid offset AND it lands on the next T_NEWLINE, jump
                // straight there without scanning the comment.  The
                // T_NEWLINE check guards the LAST line of a program, where
                // skip points just past the line terminator into the
                // program-end 0,0 terminator (not a real T_NEWLINE).
                // The comment must also lie in the line line_start describes:
                // NEXT, LOOP, RETURN and IRETURN jump into the middle of a
                // line without crossing its T_NEWLINE, and a comment reached
                // that way (FOR i = 1 TO 3 : ' c) would otherwise skip to the
                // line after the one last crossed - out of the loop.
                if (line_start != NULL)
                {
                    int line_skip = line_start[1]; // the skip byte
                    if (line_skip >= 3 && line_skip != T_NEWLINE_SKIP_NONE && line_skip != 0xFF && p > line_start && p < line_start + line_skip && line_start[line_skip] == T_NEWLINE)
                    {
                        p = line_start + line_skip;
                        continue;
                    }
                }
                nextstmt = cmdline = p + 1;
            }
            else if (commandtbl_is_cmd(p))
                nextstmt = cmdline = p + sizeof(CommandToken); // a command token
            else
                nextstmt = cmdline = p; // a call to a user SUB starts with its name, which can be
                                        // one letter: skipping two bytes would pass the line's end
            skipspace(cmdline);
            skipelement(nextstmt);
            if (*p && *p != '\'')
            {                                  // ignore a comment line
                SkipLevels = g_LocalIndex | (gosubindex << 16); // save these if we need to cleanup after an error
#define EXEC_ONE_STATEMENT()                                            \
    do                                                                  \
    {                                                                   \
        if (commandtbl_is_cmd(p))                                       \
        {                                                               \
            cmdtoken = commandtbl_decode(p);                            \
            if (g_perf_cmdcount && cmdtoken < PERF_CMDTOKEN_MAX)        \
                g_perf_cmdcount[cmdtoken]++;                            \
            targ = T_CMD;                                               \
            CmdTokenPtr = p;                                            \
            if (!SymAwareCommand(cmdtoken))                             \
                cmdline = SymExpandStatement(cmdline);                  \
            commandtbl[cmdtoken].fptr();                                \
        }                                                               \
        else                                                            \
        {                                                               \
            if (!isnamestartsym(*p) && *p == '~')                       \
                StandardError(36);                                      \
            else if (!isnamestartsym(*p))                               \
                error("Invalid character: @", (int)(*p));               \
            {                                                           \
                i = FindSubFun(p, false);                               \
                if (i >= 0)                                             \
                {                                                       \
                    if (g_option_profiling)                             \
                    {                                                   \
                        g_perf_usercmd_count++;                         \
                        if (g_perf_subcall_count && i < MAXSUBFUN)      \
                            g_perf_subcall_count[i]++;                  \
                    }                                                   \
                    DefinedSubFun(false, p, i, NULL, NULL, NULL, NULL); \
                }                                                       \
                else                                                    \
                    StandardError(36);                                  \
            }                                                           \
        }                                                               \
    } while (0)

                EXEC_ONE_STATEMENT();
#undef EXEC_ONE_STATEMENT
            tail:
                if (OptionErrorSkip)
                {
                    SkipLevels = g_LocalIndex | (gosubindex << 16); // the statement is over: an error in the checks below
                                                                    // must not undo its call or its return
                    if (OptionErrorSkip > 0 && OptionErrorSkip < 100000 && ExecDepth <= ErrorSkipDepth)
                    {
                        OptionErrorSkip--; // if OPTION ERROR SKIP decrement the count - we do not error if it is greater than zero
                        ErrorSkipDepth = ExecDepth; // (a count left when a FUNCTION returns goes on in its caller)
                    }
                }
                if (g_TempMemoryIsChanged)
                    ClearTempMemory(); // at the end of each command we need to clear any temporary string vars
#if !defined(PICOMITEWEB) || defined(PICOMITEPICOCALC) || defined(PICOMITEWEBUSB)
                if (core1stack[0] != 0x12345678)
                    error("CPU2 Stack overflow");
#endif
                if (!OptionNoCheck)
                {
                    CheckAbort();
                    check_interrupt(); // check for an MMBasic interrupt or touch event and handle it
                }
            }
            p = nextstmt;
        }
        if ((p[0] == 0 && p[1] == 0) || (p[0] == 0xff && p[1] == 0xff))
            break; // the end of the program is marked by TWO zero chars, empty flash by two 0xff
    }
    memcpy(ErrNext, SaveErrNext, sizeof(jmp_buf)); // restore old jump buffer
    SetCall(SaveCall);
    SkipLevels = SaveLevels;
    ExecDepth = MyDepth - 1;
}

// searches the subfun[] table to locate a defined sub or fun
// returns with the index of the sub/function in the table or -1 if not found
// if type = 0 then look for a sub otherwise a function
// (In flash: a name read through a symbol reaches it once a run, FindSubFun
// keeping the answer in SymS, so only text names - EXECUTE, the prompt - use
// it more; noinline, as GCC would otherwise put it back into FindSubFun.)
static __attribute__((noinline)) int FindSubFunText(unsigned char *p, int type)
{
    unsigned char name[MAXVARLEN];
    const unsigned char *nv;
    struct s_nameslot *s;
    int nl, i;
    NameView(p, &nv, &nl);
    if (nl == 0)
        return -1;
    if (nl >= MAXVARLEN) // at most 31 characters, as for a variable
        error("Variable name too long");
    for (i = 0; i < nl; i++)
        name[i] = mytoupper(nv[i]);
    s = NameFind(name, nl, NameHash(name, nl), (1 << NK_SUB) | (1 << NK_FUN));
    if (s == NULL)
        return -1;
    // it must also be the kind asked for: a SUB or CSUB for a statement (type 0),
    // a FUNCTION for an expression (type 1), or either (type < 0, for FindSubFun's
    // binding of a symbol).  A name is never both.
    if (type >= 0 && s->kind != (type ? NK_FUN : NK_SUB))
        return -1;
    return s->target;
}

// A symbol remembers the SUB/FUNCTION of its name (see Symbols.h)
#if defined(PICOMITEWEB) && !defined(rp2350)
int FindSubFun(unsigned char *p, int type) // (RAM is too short on the RP2040 WebMite)
#else
int __not_in_flash_func(FindSubFun)(unsigned char *p, int type)
#endif
{
    int k;
    if (issymbol(*p) && (k = SymCanonAt(p)) >= 0)
    {
        int i = SymS[k];
        if (i == SYM_UNBOUND)
            i = SymS[k] = FindSubFunText(p, -1);
        if (i >= 0)
        { // the kind is checked as the text search does (on both chips since main's item 9)
            CommandToken tkn = commandtbl_decode(subfun[i]);
            if (type == 0 ? !(tkn == cmdSUB || tkn == cmdCSUB) : !(tkn == cmdFUN))
                return -1;
        }
        return i;
    }
    return FindSubFunText(p, type);
}

// BYVAL (kind 'V') or BYREF (kind 'R') at the start of a parameter in a
// SUB/FUNCTION definition, written as one word or as BY VAL.  Returns the
// start of the parameter's name, or NULL if the keyword is not there.
unsigned char *CheckByKeyword(unsigned char *p, int kind) // (Route B's survey reads parameters with it)
{
    unsigned char *q;
    const unsigned char *s;
    int l;
    NameView(p, &s, &l);
    if (l < 2 || mytoupper(s[0]) != 'B' || mytoupper(s[1]) != 'Y')
        return NULL; // (the common case: a parameter's name)
    if ((q = checkstring(p, (unsigned char *)(kind == 'V' ? "BYVAL" : "BYREF"))) != NULL)
        return q;
    if ((q = checkstring(p, (unsigned char *)"BY")) != NULL)
        return checkstring(q, (unsigned char *)(kind == 'V' ? "VAL" : "REF"));
    return NULL;
}

// Argument-value union — file scope so the static argval array can use it.
union u_argval
{
    MMFLOAT f;         // the value if it is a float
    long long int i;   // the value if it is an integer
    MMFLOAT *fa;       // pointer to the allocated memory if it is an array of floats
    long long int *ia; // pointer to the allocated memory if it is an array of integers
    unsigned char *s;  // pointer to the allocated memory if it is a string
};

// Static argval-area arrays for DefinedSubFun. The common case (no overlap
// between two DefinedSubFun arg-evaluation windows) just points at these
// directly — no heap allocation, no large memset. Overlap can only happen
// when an actual arg expression itself calls a user-defined function (e.g.
// Foo(Bar(x))); the nested call then falls back to individual GetSystemMemory
// allocations.
struct s_callblock
{
    union u_argval argval[MAX_ARG_COUNT];
    int argtype[MAX_ARG_COUNT];
    int argVarIndex[MAX_ARG_COUNT];
    unsigned char argbuf1[STRINGSIZE];
    unsigned char *argv1[MAX_ARG_COUNT];
    unsigned char argbuf2[STRINGSIZE];
    unsigned char *argv2[MAX_ARG_COUNT];
    uint32_t outermem; // DefinedSubFunMem of the call that this one is an argument of, or 0
    int level;         // DefinedSubFunLocalIndex of this one
    unsigned char argbyref[MAX_ARG_COUNT];
#ifdef STRUCTENABLED
    unsigned char argsize[MAX_ARG_COUNT]; // a variable argument's size: a string's LENGTH (a member's own) or a structure's type
#endif
};
#ifdef rp2350
static struct s_callblock s_callblock;
bool defsubfun_static_in_use = false; // (let go by the call that has it: CallArgsDone, or the prompt)
#endif
// the call whose arguments are being read is again the one with this block (0: none)
static void SetCall(uint32_t mem)
{
    DefinedSubFunMem = mem;
    if (mem)
        DefinedSubFunLocalIndex = ((struct s_callblock *)mem)->level;
}
// a call's arguments are done: its block goes, and an error is again the business of the call it is an argument of
static inline __attribute__((always_inline)) void CallArgsDone(struct s_callblock *block)
{
    SetCall(block->outermem);
#ifdef rp2350
    if (block == &s_callblock)
        defsubfun_static_in_use = false;
    else
#endif
        FreeMemory((void *)block);
}
// the value of the variable at av->s, of *type, in its place: for a BYVAL parameter or a constant.  It was evaluated
// for this, which worked out an element's index a second time: s a(n()).  A structure is left to evaluate() (*type 0).
static __attribute__((noinline)) void MIPS16 ArgValue(union u_argval *av, int *type)
{
    unsigned char *p = av->s;
    int t = TypeMask(*type);
    *type = 0; // (error() frees av->s of a T_STR argument)
    if (t & T_STR)
    {
        unsigned char *s = GetMemory(STRINGSIZE);
        Mstrcpy(s, p);
        av->s = s;
    }
    else if (t & (T_INT | T_NBR))
        av->i = *(long long int *)p; // (or the float: the same eight bytes)
    else
        return;
    *type = t;
}
// This function is responsible for executing a defined subroutine or function.
// As these two are similar they are processed in the one lump of code.
//
// The arguments when called are:
//   isfun    = true if we are executing a function
//   cmd      = pointer to the command name used by the caller (in program memory)
//   index    = index into subfun[i] which points to the definition of the sub or funct
//   fa, i64a, sa and typ are pointers to where the return value is to be stored (used by functions only)
// Create the local array that receives an array function's result and return
// a pointer to its data block.  fun_name is the bare function name and dims
// points at the "(d1 [,d2 ...])" text in the definition line; the two are
// joined in a buffer so findvar's normal dimension parsing (constant
// expressions, OPTION BASE, MAXDIM checks) does all the work.  *count is set
// to the total element count.  (NOT in RAM for size savings.)
// noinline on rp2350 only: DefinedSubFun is RAM-resident there and GCC would
// otherwise inline this body into RAM.  On RP2040 the LOWRAM variants have a
// flash DefinedSubFun (inlining is free) and the others have RAM to spare
// but tight flash, so inlining is preferred.
#ifdef rp2350
static void __attribute__((noinline)) * FunArrayCreate(unsigned char *fun_name, unsigned char *dims, int FunType, int *count)
#else
static void MIPS16 *FunArrayCreate(unsigned char *fun_name, unsigned char *dims, int FunType, int *count)
#endif
{
    unsigned char nbuf[MAXVARLEN + 84];
    int nl = strlen((char *)fun_name);
    int depth = 0, inquote = false, d;
    unsigned char *dp = dims;

    memcpy(nbuf, fun_name, nl);
    do
    {
        if (*dp == 0 || nl >= (int)sizeof(nbuf) - 1)
            error("Dimensions");
        if (*dp == '\"')
            inquote = !inquote;
        if (!inquote)
        {
            // paren-function tokens (eg INT() carry their own opening bracket
            if (*dp == '(' || (tokentype(*dp) & T_FUN))
                depth++;
            else if (*dp == ')')
                depth--;
        }
        nbuf[nl++] = *dp++;
    } while (depth > 0);
    nbuf[nl] = 0;
    findvar(nbuf, FunType | V_FUNCT); // create the local array
    *count = 1;
    for (d = 0; d < MAXDIM && !DimIsEnd(RAW_DIM((*VREC(g_VarIndex)), d)); d++)
        *count *= DimElements(RAW_DIM((*VREC(g_VarIndex)), d));
    return VREC(g_VarIndex)->val.s; // the base of the data block
}

// Check for an array return type (eg AS INTEGER(6)) following the AS <type>
// clause of a function definition.  Returns a pointer to the dimension list
// or NULL if there is none.  An unsanctioned call (any context other than
// cmd_let's whole-array assignment) is rejected HERE, before DefinedSubFun
// has incremented gosubindex or run the body: erroring later would leak a
// gosub frame when the error is skipped with ON ERROR IGNORE (the error
// unwind only decrements gosubindex while DefinedSubFunMem is set), and it
// would also run the function's side effects before failing.
// (NOT in RAM for size savings.)
#ifdef rp2350
static unsigned char __attribute__((noinline)) * CheckFunArrayDef(unsigned char *p, int FunType, int sanctioned, unsigned char *callerlp)
#else
static unsigned char MIPS16 *CheckFunArrayDef(unsigned char *p, int FunType, int sanctioned, unsigned char *callerlp)
#endif
{
    skipspace(p);
    if (*p != '(')
        return NULL;
    if (!(FunType & (T_INT | T_NBR)))
        error("Variable type"); // array functions must be INTEGER or FLOAT
    if (!sanctioned)
    {
        CurrentLinePtr = callerlp; // report at the call site, not the definition
        error("Array function is only valid in an array assignment");
    }
    return p;
}

// Copy an array function's result to temp memory at the caller's level so it
// survives ClearVars, and flag the array return for the caller to consume
// (cf CopyStructReturn).  Only reached for sanctioned calls - every other
// context was rejected in CheckFunArrayDef before the body ran, which is
// what keeps guard code and veneers out of the RAM-resident evaluator paths.
// (NOT in RAM for size savings.)
#ifdef rp2350
static unsigned char __attribute__((noinline)) * FunArrayReturn(void *base, int count)
#else
static unsigned char MIPS16 *FunArrayReturn(void *base, int count)
#endif
{
    unsigned char *tmp;
    g_LocalIndex--; // allocate at the caller's level
    tmp = GetTempMemory(count * 8);
    g_LocalIndex++;
    memcpy(tmp, base, count * 8); // MMFLOAT and long long int are both 8 bytes
    g_FunReturnArrayCount = count;
    return tmp;
}

/* P6 F1: a SUB's or FUNCTION's parameter list as DefinedSubFun reads it, read
   on its first call by the code that read it on every call before, and kept
   for the run with the symbol bindings (SubLayoutFree and SubLayoutForget are
   called where they are freed and forgotten). */
#define SL_BYVAL 1
#define SL_BYREF 2
struct s_subparam
{
    unsigned char *name; // the parameter's text as findvar is given it (to its AS, terminated)
    int type;            // its AS type, or T_NOTYPE
    int structarg;       // g_StructArg as reading that type left it
    int by;              // SL_BYVAL, SL_BYREF or 0
};
struct s_sublayout
{
    unsigned char *def;    // subfun[] as it was read (a stale layout is read again)
    unsigned char *body;   // the body's first statement
    int argc2;             // makeargs' count for the parameter list
    struct s_subparam p[]; // each parameter, (argc2 + 1) / 2 of them
};
static struct s_sublayout **SubLay; // per subfun[] index (SubLayN of them), NULL = not read yet
static int SubLayN;                 // the table's entries: the program's SUBs when it was made
static int SubLayNone;              // no memory for the table: every call reads its definition
/* The layouts are packed into blocks of SL_BLOCK bytes, taken as they are
   needed and linked through their first word (a block of the heap is a whole
   number of pages: a layout in a block of its own left most of a 256-byte
   page unused on the RP2040). */
#define SL_BLOCK 1024
static unsigned char *SubLayBlock; // the newest block, or NULL
static unsigned char *SubLayNext;  // where in it the next layout goes
static int SubLayRoom;             // and the bytes left after that

void SubLayoutForget(void)
{
    SubLay = NULL;
    SubLayN = 0;
    SubLayNone = 0;
    SubLayBlock = NULL;
    SubLayRoom = 0;
}

void SubLayoutFree(void)
{
    unsigned char *b = SubLayBlock, *older;
    while (b != NULL)
    {
        older = *(unsigned char **)b;
        FreeMemorySafe((void **)&b);
        b = older;
    }
    if (SubLay != NULL)
        FreeMemorySafe((void **)&SubLay);
    SubLayoutForget();
}

static void *SubLayoutMemory(int size)
{
#ifdef rp2350
    if (PSRAMsize)
        return GetPSMemoryNull(size); // (as the bindings' cold block: SRAM is the program's)
#endif
    return GetMemoryNull(size);
}

// room for a layout of size bytes in the blocks (a new block if the newest has
// too little left), or NULL if there is no memory for one
static struct s_sublayout *SubLayoutPlace(int size)
{
    size = (size + 3) & ~3;
    if (size > SubLayRoom)
    {
        int n = size + (int)sizeof(void *) > SL_BLOCK ? size + (int)sizeof(void *) : SL_BLOCK;
        unsigned char *b = SubLayoutMemory(n);
        if (b == NULL)
            return NULL;
        *(unsigned char **)b = SubLayBlock;
        SubLayBlock = b;
        SubLayNext = b + sizeof(void *);
        SubLayRoom = n - sizeof(void *);
    }
    SubLayNext += size;
    SubLayRoom -= size;
    return (struct s_sublayout *)(SubLayNext - size);
}

// The parameter list at p of subfun[index], read as DefinedSubFun read it,
// errors and all (in the argument buffers it passes); kept if there is
// memory, else in temporary memory at the caller's level for this call.
#ifdef rp2350
static __attribute__((noinline)) struct s_sublayout *SubLayoutBuild(int index, unsigned char *p, unsigned char *argbuf2, unsigned char **argv2)
#else
static struct s_sublayout MIPS16 *SubLayoutBuild(int index, unsigned char *p, unsigned char *argbuf2, unsigned char **argv2)
#endif
{
    struct s_sublayout *L;
    unsigned char *q, *tp, *names;
    int argc2 = 0, i, n, size, pass, by, type;
    if (*p)
        makeargs(&p, MAX_ARG_COUNT, argbuf2, argv2, &argc2, (*p == '(') ? (unsigned char *)"(," : (unsigned char *)",");
    if (argc2 && (argc2 & 1) == 0)
        error("Argument list");
    n = (argc2 + 1) / 2;
    size = sizeof(struct s_sublayout) + n * sizeof(struct s_subparam);
    L = NULL;
    names = NULL;
    // twice: reading (every error raised) and sizing, then filling
    for (pass = 0; pass < 2; pass++)
    {
        for (i = 0; i < argc2; i += 2)
        {
            q = argv2[i];
            skipspace(q);
            by = 0;
            if ((tp = CheckByKeyword(q, 'V')) != NULL)
                by = SL_BYVAL;
            else if ((tp = CheckByKeyword(q, 'R')) != NULL)
                by = SL_BYREF;
            if (tp != NULL)
                q = tp; // skip to the variable start
            type = T_NOTYPE;
            tp = skipvar(q, false); // point to after the variable
            skipspace(tp);
            if (*tp == tokenAS)
            {                                              // are we using Microsoft syntax (eg, AS INTEGER)?
                CheckIfTypeSpecified(tp + 1, &type, true); // and get the type
                if (!(type & T_IMPLIED))
                    error("Variable type");
            }
            else
                tp = q + strlen((char *)q); // (the text findvar is given ends at AS, or at the end)
            if (pass == 0)
                size += tp - q + 1;
            else
            {
                struct s_subparam *sp = &L->p[i >> 1];
                memcpy(names, q, tp - q);
                names[tp - q] = 0;
                sp->name = names;
                names += tp - q + 1;
                sp->type = type;
#ifdef STRUCTENABLED
                sp->structarg = g_StructArg; // (what the AS type left, as findvar was given it)
#else
                sp->structarg = -1;
#endif
                sp->by = by;
            }
        }
        if (pass == 0)
        {
            if (SubLay == NULL && !SubLayNone)
            {
                SubLayN = NameSubs; // (index is one of them)
                if ((SubLay = SubLayoutMemory(SubLayN * sizeof(*SubLay))) == NULL)
                    SubLayNone = 1;
            }
            // a stale layout (subfun[] has changed) is replaced, its space
            // left until the blocks are freed with the bindings
            if (SubLay != NULL && index < SubLayN)
                L = SubLay[index] = SubLayoutPlace(size);
            if (L == NULL)
                L = GetTempMemory(size); // at the caller's level: gone at the end of its statement
            L->def = subfun[index];
            L->argc2 = argc2;
            names = (unsigned char *)&L->p[n];
        }
    }
    skipelement(p); // point to the body of the sub/fun
    L->body = p;
    return L;
}

// BYVAL refuses an array (an element of one is fine).  Only a variable can be
// one: DefinedSubFun calls this only for a variable argument, since an
// expression's argVarIndex is 0, which is some other variable (a SUB whose
// first parameter was an array got "Array as BYVAL not allowed" for an
// expression passed BYVAL).  In flash: it runs for BYVAL parameters only.
static __attribute__((noinline)) void ByValArrayCheck(unsigned char *arg, int vindex)
{
    unsigned char *tp = arg;
    if (!DimIsRealArray(RAW_DIM((*VREC(vindex)), 0)))
        return;
    do
    {
        tp++;
    } while (*tp != '('); // an array or an element: its bracket
    tp++;
    skipspace(tp);
    if (*tp == ')')
        error("Array as BYVAL not allowed $", arg);
}

/* The parameter l is an array: it becomes the caller's v, whose data is at data. For an element, p a(3), that is the rest of
   the array from there on: its bounds were the whole one's, and the last of them were past its end (issue #194). With more
   than one dimension it is the last that is less; an element so far on that no whole row is left is an array of one
   dimension. */
static void __attribute__((noinline)) MIPS16 ArrayParam(struct s_vartbl *l, const struct s_vartbl *v, unsigned char *data)
{
    int off = data - v->val.s, size = 8, n = 1, row = 1, last = 0;
    l->val.s = data;
    l->type |= T_PTR;  // (so that its memory is not freed)
    l->size = v->size; // a string's length
    for (int j = 0; j < MAXDIM; j++)
        RAW_DIM((*l), j) = RAW_DIM((*v), j);
    if (off == 0)
        return;
#ifdef STRUCTENABLED
    if (v->type & T_STRUCT)
        size = g_structtbl[v->size]->total_size;
    else
#endif
        if (v->type & T_STR)
        size = v->size + 1;
    for (int j = 0; j < MAXDIM && !DimIsEnd(RAW_DIM((*v), j)); j++)
    {
        row = n;
        last = j;
        n *= DimElements(RAW_DIM((*v), j));
    }
    n -= off / size; // the elements left
    if (n < row)
    {
        for (int j = 1; j < MAXDIM; j++)
            RAW_DIM((*l), j) = 0;
        last = 0;
        row = 1;
    }
    RAW_DIM((*l), last) = DimEncode(n / row - 1 + g_OptionBase);
}
#if LOWRAM
/* (in RAM on the LOWRAM builds too since the RAM review of 2026-10-02 freed
   the room: every SUB and FUNCTION call runs it) */
void MIPS16 __not_in_flash_func(DefinedSubFun)(int isfun, unsigned char *cmd, int index, MMFLOAT *fa, long long int *i64a, unsigned char **sa, int *typ)
{
#else
#if defined(rp2350)
void __not_in_flash_func(DefinedSubFun)(int isfun, unsigned char *cmd, int index, MMFLOAT *fa, long long int *i64a, unsigned char **sa, int *typ)
{
#else
void MIPS16 __not_in_flash_func(DefinedSubFun)(int isfun, unsigned char *cmd, int index, MMFLOAT *fa, long long int *i64a, unsigned char **sa, int *typ)
{
#endif
#endif

    unsigned char *p, *s, *tp, *ttp;
    int tcmdtoken; // cmdtoken across a FUNCTION's body (an unsigned char lost the token's high bits)
    unsigned char *CallersLinePtr, *SubLinePtr = NULL;
    unsigned char *argbuf1;
    unsigned char **argv1;
    int argc1;
    unsigned char *argbuf2;
    unsigned char **argv2;
    int argc2;
    unsigned char fun_name[MAXVARLEN + 2]; // a name of MAXVARLEN characters, a type suffix and the terminator
    unsigned char funsym[8];               // the name as its symbol and suffix, when it is one (see Symbols.h)
    unsigned char *funvar = fun_name;      // what the function's variable is made from
    struct s_callblock *block;
    unsigned char *argbyref;
#ifdef STRUCTENABLED
    unsigned char *argsize;
#endif
    int i;
    int ArgType, FunType;
    unsigned char *FunArrayDims = NULL; // "(d1[,d2...])" text when the function returns an array
    int FunArrayCount = 0;              // its total element count
    int *argtype;
    union u_argval *argval;
    int *argVarIndex;
    struct s_sublayout *L; // the definition's parameter list, as read on its first call (P6 F1)

    // Errors generated after gosubindex is incremented need to restore the original value
    // Any variables created if LocalIndex was incremented also need to be cleared
    // Memory allocated to *argval needs to be recovered.
    // This allows unit tests to recover cleanly from skipped errors.i.e. ON ERROR SKIP
    // cmd_let's whole-array assignment announces itself by setting the
    // array-return flag to -1; capture that sanction and reset the flag
    int FunArraySanctioned = (g_FunReturnArrayCount < 0);
    g_FunReturnArrayCount = 0;

    CallersLinePtr = CurrentLinePtr;
    SubLinePtr = subfun[index];            // used for error reporting
    p = SubLinePtr + sizeof(CommandToken); // point to the sub or function definition
    skipspace(p);
    ttp = p;

    // copy the sub/fun name from the definition into temp storage and terminate
    // p is left pointing to the end of the name (ie, start of the argument list in the definition)
    CurrentLinePtr = SubLinePtr; // report errors at the definition
    unsigned char defsuffix = 0, callsuffix = 0;
    if (issymbol(*p))
    {
        const unsigned char *nv;
        int nl;
        memcpy(funsym, p, symbolsize(*p));
        funsym[symbolsize(*p)] = 0;
        funvar = funsym;
        p = NameView(p, &nv, &nl);
        if (nl > MAXVARLEN)
            nl = MAXVARLEN;
        memcpy(fun_name, nv, nl);
        tp = fun_name + nl;
    }
    else
    {
        tp = fun_name;
        *tp++ = *p++;
        while (isnamechar(*p))
            *tp++ = *p++;
    }
    if (*p == '$' || *p == '%' || *p == '!')
    {
        if (!isfun)
        {
            error("Type specification is invalid: @", (int)(*p));
        }
        defsuffix = *p;
        *tp++ = *p++;
    }
    *tp = 0;
    if (funvar == funsym && defsuffix)
    { // the suffix goes after the symbol
        int k = strlen((char *)funsym);
        funsym[k] = defsuffix;
        funsym[k + 1] = 0;
    }

    if (isfun && *p != '(' /*&& (*SubLinePtr != cmdCFUN)*/)
        error("Function definition");

    // find the end of the caller's identifier, tp is left pointing to the start of the caller's argument list
    CurrentLinePtr = CallersLinePtr; // report errors at the caller
    if (issymbol(*cmd))
        tp = cmd + symbolsize(*cmd);
    else
    {
        tp = cmd + 1;
        while (isnamechar(*tp))
            tp++;
    }
    if (*tp == '$' || *tp == '%' || *tp == '!')
    {
        if (!isfun)
            error("Type specification");
        callsuffix = *tp;
        tp++;
    }
    // the names are the same (FindSubFun matched them) so only the suffixes can differ
    if (defsuffix != callsuffix)
        error("Inconsistent type suffix");

    // if this is a function we check to find if the function's type has been specified with AS <type> and save it
    CurrentLinePtr = SubLinePtr; // report errors at the definition
    FunType = T_NOTYPE;
#ifdef STRUCTENABLED
    int SavedStructArg = -1; // Save struct index for function return type
#endif
    if (isfun)
    {
        ttp = skipvar(ttp, false); // point to after the function name and bracketed arguments
        skipspace(ttp);
        if (*ttp == tokenAS)
        {                                                    // are we using Microsoft syntax (eg, AS INTEGER)?
            ttp++;                                           // step over the AS token
            ttp = CheckIfTypeSpecified(ttp, &FunType, true); // get the type
            if (!(FunType & T_IMPLIED))
                error("Variable type");
            // an array return type, eg AS INTEGER(6): remember where the
            // dimension list starts for when the local array is created
            FunArrayDims = CheckFunArrayDef(ttp, FunType, FunArraySanctioned, CallersLinePtr);
#ifdef STRUCTENABLED
            SavedStructArg = g_StructArg; // Save before argument processing overwrites it
#endif
        }
        FunType |= (V_FIND | V_DIM_VAR | V_LOCAL | V_EMPTY_OK);
    }

    // from now on
    // tp  = the caller's argument list
    // p   = the argument list for the definition
    skipspace(tp);
    skipspace(p);

    // a SUB or CSUB called with its arguments in brackets, MySub(a, b): nothing may follow the
    // closing bracket. MySub (a - b) \ 8 - 1 passed a - b and dropped the rest without a word, as
    // MySub (a), b dropped b. (A FUNCTION's bracket is followed by the rest of its expression.)
    if (!isfun && *tp == '(')
    {
        CurrentLinePtr = CallersLinePtr; // the error is the caller's
        checkend(getclosebracket(tp) + 1);
        CurrentLinePtr = SubLinePtr;
    }

    // similar if this is a CSUB
    CommandToken tkn = commandtbl_decode(SubLinePtr);
    if (tkn == cmdCSUB)
    {
        CallCFunction(SubLinePtr, tp, p, CallersLinePtr); // run the CSUB
        g_TempMemoryIsChanged = true;                     // signal that temporary memory should be checked
        return;
    }
    // from now on we have a user defined sub or function (not a C routine)

    if (gosubindex >= GosubLimit)
        error("Too many nested SUB/FUN");
    errorstack[gosubindex] = CallersLinePtr;
    substack[gosubindex] = SubLinePtr;                  // for STATIC: the variables belong to this SUB/FUNCTION
    gosubstack[gosubindex++] = isfun ? NULL : nextstmt; // NULL signifies that this is returned to by ending ExecuteProgram()
    // the block for the arguments: the static one, or a zeroed one from the heap while that is in use (an argument
    // that calls a FUNCTION)
#ifdef rp2350
    if (!defsubfun_static_in_use)
    {
        defsubfun_static_in_use = true;
        block = &s_callblock;
        memset(block->argtype, 0, sizeof(block->argtype) + sizeof(block->argVarIndex));
    }
    else
#endif
        block = GetSystemMemory(sizeof(struct s_callblock));
    argval = block->argval;
    argtype = block->argtype;
    argVarIndex = block->argVarIndex;
    argbuf1 = block->argbuf1;
    argv1 = block->argv1;
    argbuf2 = block->argbuf2;
    argv2 = block->argv2;
    argbyref = block->argbyref;
#ifdef STRUCTENABLED
    argsize = block->argsize;
#endif
    block->outermem = DefinedSubFunMem; // the call this one is an argument of, if it is (error())
    block->level = DefinedSubFunLocalIndex = g_LocalIndex; // save the LocalIndex
    DefinedSubFunMem = (uint32_t)block;     // arg processing in progress (checked by the error handler, which undoes the call)
    // now split up the arguments in the caller
    CurrentLinePtr = CallersLinePtr; // report errors at the caller
    argc1 = 0;
    if (*tp)
        makeargs(&tp, MAX_ARG_COUNT, argbuf1, argv1, &argc1, (*tp == '(') ? (unsigned char *)"(," : (unsigned char *)",");

    // the arguments in the definition, as read on its first call (P6 F1)
    CurrentLinePtr = SubLinePtr; // any errors must be at the definition
    L = SubLay != NULL && index < SubLayN && SubLay[index] != NULL && SubLay[index]->def == subfun[index] ? SubLay[index] : SubLayoutBuild(index, p, argbuf2, argv2);
    argc2 = L->argc2;

    // error checking
    CurrentLinePtr = CallersLinePtr; // report errors at the caller
    if (argc1 > argc2 || (argc1 && (argc1 & 1) == 0))
        error("Argument list");

    // step through the arguments supplied by the caller and get the value supplied
    // these can be:
    //    - missing (ie, caller did not supply that parameter)
    //    - a variable, in which case we need to get a pointer to that variable's data and save its index so later we can get its type
    //    - an expression, in which case we evaluate the expression and get its value and type
    for (i = 0; i < argc2; i += 2)
    { // count through the arguments in the definition of the sub/fun
        if (i < argc1 && *argv1[i])
        {
            // check if the argument is a valid variable
            if (i < argc1 && isnamestartsym(*argv1[i]) && *skipvar(argv1[i], false) == 0)
            {
                // yes, it is a variable (or perhaps a user defined function which looks the same)?
                if (!(FindSubFun(argv1[i], 1) >= 0 && strchr((char *)argv1[i], '(') != NULL))
                {
                    // yes, this is a valid variable.  set argvalue to point to the variable's data and argtype to its type
                    argval[i].s = findvar(argv1[i], V_FIND | V_EMPTY_OK); // get a pointer to the variable's data
#ifdef STRUCTENABLED
                    argsize[i] = VREC(g_VarIndex)->size;
                    // For struct member access, use the member's type and size instead of the struct's
                    if ((VREC(g_VarIndex)->type & T_STRUCT) && g_StructMemberType != 0)
                    {
                        argtype[i] = g_StructMemberType;
                        argsize[i] = g_StructMemberSize;
                    }
                    else
#endif
                        argtype[i] = VREC(g_VarIndex)->type; // and the variable's type
                    argVarIndex[i] = g_VarIndex;
                    if (argtype[i] & T_CONST)
                    {
                        if (emptyarray)
                            argtype[i] = 0;
                        else
                            ArgValue(&argval[i], &argtype[i]); // we don't want to point to a constant
                    }
                    else
                    {
                        argtype[i] |= T_PTR; // flag this as a pointer
                    }
                }
            }

            // BYVAL or BYREF in the sub/fun definition (as read on its first call)
            argbyref[i] = 0;
            if (L->p[i >> 1].by == SL_BYVAL)
            { // if BYVAL: an array is refused (only a variable argument can be one)
                if (argtype[i] & T_PTR)
                {
                    ByValArrayCheck(argv1[i], argVarIndex[i]);
                    ArgValue(&argval[i], &argtype[i]); // (and the caller's pointer flag removed)
                }
            }
            else if (L->p[i >> 1].by == SL_BYREF)
            { // if BYREF
                if ((argtype[i] & T_PTR) == 0)
                    error("Variable required for BYREF $", argv1[i]);
                argbyref[i] = 1;
            }

            // if argument is present and is not a pointer to a variable then evaluate it as an expression
            if (argtype[i] == 0)
            {
                long long int ia;
                int argt = T_NOTYPE;
                evaluate(argv1[i], &argval[i].f, &ia, &s, &argt, false); // get the value and type of the argument
                if (argt & T_INT)
                    argval[i].i = ia;
                else if (argt & T_STR)
                {
                    argval[i].s = GetMemory(STRINGSIZE);
                    Mstrcpy(argval[i].s, s);
                }
                argtype[i] = argt; // only now: error() frees argval[i].s of a T_STR argument
            }
        }
    }

    // now we step through the parameters in the definition of the sub/fun
    // for each one we create the local variable and compare its type to that supplied in the callers list
    CurrentLinePtr = SubLinePtr; // any errors must be at the definition
    if (CallersLinePtr == NULL && g_LocalIndex == 0)
    { // a call typed at the prompt, over the locals an error or a break left in a SUB or FUNCTION on the level this
      // call takes ("Local variable already declared"): that call is over. (Not at the prompt itself: CONTINUE
      // after a break needs them, and its loops)
        if (g_hashlistpointer)
            ClearVars(1, true);
        if (ContinueLocalIndex)
            ContinuePoint = NULL; // (its variables and loops are lost: "Cannot continue")
    }
    g_LocalIndex++;
#ifdef SUBPROFILE
    EnterLocalFrame();         // open a new local-variable frame for this sub/fun
    g_current_sub_idx = index; // for trace-cache per-sub opt-in
#endif
    for (i = 0; i < argc2; i += 2)
    {                                // count through the arguments in the definition of the sub/fun
        ArgType = L->p[i >> 1].type; // its AS type, as read on the first call
#ifdef STRUCTENABLED
        if (ArgType != T_NOTYPE)
            g_StructArg = L->p[i >> 1].structarg; // as reading the type left it
#endif
        ArgType |= (V_FIND | V_DIM_VAR | V_LOCAL | V_EMPTY_OK);
        tp = findvar(L->p[i >> 1].name, ArgType); // declare the local variable
        if (DimIsRealArray(RAW_DIM((*VREC(g_VarIndex)), 0)))
            error("Argument list"); // if it is an array it must be an empty array

        CurrentLinePtr = CallersLinePtr; // report errors at the caller

        // if the definition called for an array, special processing and checking will be required
        if (DimIsEmptyParam(RAW_DIM((*VREC(g_VarIndex)), 0)))
        {
            // no argument for an array parameter: argtype, argVarIndex and argv1 are not set for it (the first loop
            // fills them only for what the caller gave), and argv1 can still hold an earlier call's text (#131)
            if (i >= argc1 || !*argv1[i])
                error("Incompatible type: ");
            // an expression is not one: argVarIndex is set for a variable only, so variable 0's dimensions were read for
            // it, and with an array there the expression's value was the address of the data (issue #184)
            if (!(argtype[i] & T_PTR) || DimIsScalar(RAW_DIM((*VREC(argVarIndex[i])), 0))
#ifdef STRUCTENABLED
                || ((VREC(argVarIndex[i])->type ^ argtype[i]) & T_STRUCT) // a structure's number or string: the array is the structures'
                || ((argtype[i] & T_STRUCT) && argsize[i] != VREC(argVarIndex[i])->size) // and a structure in one
#endif
            )
                error("Expected an array");
            if (TypeMask(VREC(g_VarIndex)->type) != TypeMask(argtype[i]))
                error("Incompatible type: $", argv1[i]);
#ifdef STRUCTENABLED
            // For struct arrays, verify the struct types match
            if ((VREC(g_VarIndex)->type & T_STRUCT) && (argtype[i] & T_STRUCT))
            {
                if (VREC(g_VarIndex)->size != VREC(argVarIndex[i])->size)
                    error("Structure type mismatch: $", argv1[i]);
            }
#endif
            ArrayParam(VREC(g_VarIndex), VREC(argVarIndex[i]), argval[i].s);
            continue; // Skip the rest of parameter handling
        }

#ifdef STRUCTENABLED
        // if the definition called for a struct, use helper (NOT in RAM for size savings)
        if (ValidateStructParam(g_VarIndex, argVarIndex[i], argval[i].s, argtype[i], argv1[i], (argtype[i] & T_STRUCT) ? argsize[i] : -1))
            continue; // Skip normal pointer/value handling below
#endif

        // if this is a pointer check and the type is NOT the same as that requested in the sub/fun definition
        if ((argtype[i] & T_PTR) && TypeMask(VREC(g_VarIndex)->type) != TypeMask(argtype[i]))
        {
            if (argbyref[i])
                error("BYREF requires same types: $", argv1[i]);
            if ((TypeMask(VREC(g_VarIndex)->type) & T_STR) || (TypeMask(argtype[i]) & T_STR))
                error("Incompatible type: $", argv1[i]);
            // make this into an ordinary argument - use argval[i].s which already points to the correct data
            // (for struct members, findvar resolved the member offset; for pointer variables, it's the target)
            argval[i].i = *(long long int *)argval[i].s;
            argtype[i] &= ~T_PTR; // and remove the pointer flag
        }

        // if this is a pointer (note: at this point the caller type and the required type must be the same)
        if (argtype[i] & T_PTR)
        {
            // the argument supplied was a variable so we must setup the local variable as a pointer
            if ((VREC(g_VarIndex)->type & T_STR) && VREC(g_VarIndex)->val.s != NULL && !VAR_INLINE_STR(VREC(g_VarIndex)))
            {
                FreeMemorySafe((void **)&VREC(g_VarIndex)->val.s); // free up the local variable's memory if it is a pointer to a string
            }
            VREC(g_VarIndex)->val.s = argval[i].s;               // point to the data of the variable supplied as an argument
            VREC(g_VarIndex)->type |= T_PTR;                     // set the type to a pointer
#ifdef STRUCTENABLED
            VREC(g_VarIndex)->size = argsize[i];                 // just in case it is a string copy the size (a member's own)
#else
            VREC(g_VarIndex)->size = VREC(argVarIndex[i])->size; // just in case it is a string copy the size
#endif
            // this is not a pointer
        }
        else if (argtype[i] != 0)
        { // in getting the memory argtype[] is initialised to zero
            // the parameter was an expression or a just straight variables with different types (therefore not a pointer))
            if ((VREC(g_VarIndex)->type & T_STR) && (argtype[i] & T_STR))
            { // both are a string
                Mstrcpy(VREC(g_VarIndex)->val.s, argval[i].s);
                FreeMemorySafe((void **)&argval[i].s);
            }
            else if ((VREC(g_VarIndex)->type & T_NBR) && (argtype[i] & T_NBR)) // both are a float
                VREC(g_VarIndex)->val.f = argval[i].f;
            else if ((VREC(g_VarIndex)->type & T_NBR) && (argtype[i] & T_INT)) // need a float but supplied an integer
                VREC(g_VarIndex)->val.f = argval[i].i;
            else if ((VREC(g_VarIndex)->type & T_INT) && (argtype[i] & T_INT)) // both are integers
                VREC(g_VarIndex)->val.i = argval[i].i;
            else if ((VREC(g_VarIndex)->type & T_INT) && (argtype[i] & T_NBR)) // need an integer but was supplied with a float
                VREC(g_VarIndex)->val.i = FloatToInt64(argval[i].f);
            else
                error("Incompatible type: $", argv1[i]);
        }
    }

    // if it is a defined command we simply point to the first statement in our command and allow ExecuteProgram() to carry on as before
    // exit from the sub is via cmd_return which will decrement g_LocalIndex
    if (!isfun)
    {
        CallArgsDone(block); // the memory used in setting up the arguments can go now
        nextstmt = L->body;  // point to the body of the subroutine
        return;
    }

    // if it is a defined function we have a lot more work to do.  We must:
    //   - Create a local variable for the function's name
    //   - Save the globals being used by the current command that caused the function to be called
    //   - Invoke another instance of ExecuteProgram() to execute the body of the function
    //   - When that returns we need to restore the global variables
    //   - Get the variable's value and save that in the return value globals (fret or sret)
    //   - Return to the expression parser
#ifdef STRUCTENABLED
    g_StructArg = SavedStructArg; // Restore struct index for function return type
#endif
    if (FunArrayDims != NULL)
        tp = FunArrayCreate(funvar, FunArrayDims, FunType, &FunArrayCount); // declare the local result array
    else
        tp = findvar(funvar, FunType | V_FUNCT); // declare the local variable
    FunType = VREC(g_VarIndex)->type;
#ifdef STRUCTENABLED
    int FunStructType = -1; // struct type index if returning a struct
#endif
    if (FunType & T_STR)
    {
        if (!VAR_INLINE_STR(VREC(g_VarIndex)))
            FreeMemorySafe((void **)&VREC(g_VarIndex)->val.s); // free the memory if it is a string
        VREC(g_VarIndex)->type |= T_PTR;
        g_LocalIndex--;                                    // allocate the memory at the previous level
        VREC(g_VarIndex)->val.s = tp = GetTempStrMemory(); // and use our own memory
        g_LocalIndex++;
    }
#ifdef STRUCTENABLED
    else if (FunType & T_STRUCT)
    {
        // Function returns a struct - save info for later copy to temp memory
        FunStructType = (int)VREC(g_VarIndex)->size;
        // tp already points to the struct data from findvar
    }
#endif
    p = L->body;         // point to the body of the function
    CallArgsDone(block); // (only here: an error above, as in the array's size, must undo the call)

    ttp = nextstmt; // save the globals used by commands
    tcmdtoken = cmdtoken;
    s = cmdline;

    ExecuteProgram(p);               // execute the function's code
    CurrentLinePtr = CallersLinePtr; // report errors at the caller

    cmdline = s; // restore the globals
    cmdtoken = tcmdtoken;
    nextstmt = ttp;

    // return the value of the function's variable to the caller
    if (FunArrayCount > 0)
        *sa = FunArrayReturn(tp, FunArrayCount); // whole-array return via temp memory
    else if (FunType & T_NBR)
        *fa = *(MMFLOAT *)tp;
    else if (FunType & T_INT)
        *i64a = *(long long int *)tp;
#ifdef STRUCTENABLED
    else if (FunType & T_STRUCT)
    {
        // Use helper to copy struct return (NOT in RAM for size savings)
        *sa = CopyStructReturn(tp, FunStructType, &g_ExprStructType);
    }
#endif
    else
        *sa = tp;                    // for a string we just need to return the local memory
    *typ = TypeMask(FunType);        // save the function type for the caller (no T_IMPLIED, from AS FLOAT: an array's
                                     // index is read by comparing the type, and was not converted: issue #184)
    ClearVars(g_LocalIndex--, true); // delete any local variables
#ifdef SUBPROFILE
    LeaveLocalFrame(); // pop this sub/fun's local frame
#endif
    g_TempMemoryIsChanged = true; // signal that temporary memory should be checked
    gosubindex--;
}

char MIPS16 *strcasechr(const char *p, int ch)
{
    char c;

    c = mytoupper(ch);
    for (;; ++p)
    {
        if (mytoupper(*p) == c)
            return ((char *)p);
        if (*p == '\0')
            return (NULL);
    }
    /* NOTREACHED */
}

char MIPS16 *fstrstr(const char *s1, const char *s2)
{
    const char *p = s1;
    const size_t len = strlen(s2);

    for (; (p = strcasechr(p, *s2)) != 0; p++)
    {
        if (strncasecmp(p, s2, len) == 0)
            return (char *)p;
    }
    return (0);
}

int str_replace_toolong = 0; // a replacement would not have fitted the line: the target was left as it was

/* Replace every occurrence of needle in target with replacement, matching
   case-blind. An occurrence counts only as a whole word: not preceded by a name
   character (unless ignoresurround bit 0, or it starts the line) and not
   followed by one (unless bit 1). An occurrence that does not count is kept as
   it is, in its own case. An empty needle matches nothing. The result must fit
   limit characters: when it would not, target is left unchanged and 0 is
   returned. */
static int MIPS16 str_replace_into(char *target, size_t limit, const char *needle, const char *replacement, uint8_t ignoresurround)
{
    char buffer[STRINGSIZE];
    char name[MAXVARLEN + 2];
    char *op = buffer;
    const char *tmp = target;
    size_t needle_len = strlen(needle);
    size_t repl_len = strlen(replacement);
    /* bit 2 (4): the needle ends in '(' and names a function: the fold takes
       LEFT$ (a$, 2) as well as LEFT$(a$, 2), the spaces between the name and
       its bracket included in what is replaced */
    int fold = (ignoresurround & 4) && needle_len > 1 && needle_len <= MAXVARLEN + 1 && needle[needle_len - 1] == '(';

    if (needle_len == 0)
        return 1;
    if (limit > MAXSTRLEN)
        limit = MAXSTRLEN;
    if (fold)
    {
        memcpy(name, needle, needle_len - 1); // the name alone is what is searched for
        name[needle_len - 1] = 0;
        needle = name;
        needle_len--;
    }
    while (1)
    {
        const char *p = fstrstr(tmp, needle);
        size_t keep = p ? (size_t)(p - tmp) : strlen(tmp); // the text before the match, or the rest
        size_t matched = needle_len;                       // the text the match covers
        const char *piece;
        size_t piece_len;

        if ((size_t)(op - buffer) + keep > limit)
            return 0;
        memcpy(op, tmp, keep);
        op += keep;
        if (p == NULL)
            break;
        if (fold)
        { // the name, any spaces, then the bracket; without the bracket it is not this function
            const char *r = p + needle_len;
            while (*r == ' ')
                r++;
            matched = (*r == '(') ? (size_t)(r + 1 - p) : 0;
        }
        if (matched && (p == target || !isnamechar(p[-1]) || (ignoresurround & 1)) &&
            (!isnameend(p[matched]) || (ignoresurround & 2)))
        {
            piece = replacement; // a whole word: replaced
            piece_len = repl_len;
        }
        else
        {
            piece = p; // part of a longer name, or the name without its bracket: kept as it is
            piece_len = matched ? matched : needle_len;
            matched = piece_len;
        }
        if ((size_t)(op - buffer) + piece_len > limit)
            return 0;
        memcpy(op, piece, piece_len);
        op += piece_len;
        tmp = p + matched;
    }
    *op = 0;
    strcpy(target, buffer);
    return 1;
}

void MIPS16 str_replace(char *target, const char *needle, const char *replacement, uint8_t ignoresurround)
{
    if (!str_replace_into(target, MAXSTRLEN, needle, replacement, ignoresurround))
        str_replace_toolong = 1;
}

/* str_replace on a program line: text in quotes and the comment after ' are
   hidden from it, a line that is a REM statement is left alone, and the
   comment is put back afterwards (the replacement is given the room it needs). */
void MIPS16 STR_REPLACE(char *target, const char *needle, const char *replacement, uint8_t ignoresurround)
{
    char *ip = target;
    int toggle = 0;
    char comment[STRINGSIZE] = {0};
    skipspace(ip);
    if (mytoupper(ip[0]) == 'R' && mytoupper(ip[1]) == 'E' && mytoupper(ip[2]) == 'M' && !isnamechar(ip[3]))
        return; // REM as a whole word: REMAINING = ... is not a comment
    while (*ip)
    {
        if (*ip == 34)
        {
            toggle = !toggle;
            ip++;
            continue;
        }
        if (toggle == 0 && *ip == '\'')
        {
            strcpy(comment, ip);
            *ip = 0;
            break;
        }
        if (toggle)
        {
            // Mark every char inside a quoted string by setting the high bit
            // so str_replace cannot match a needle that falls inside the literal.
            // tokenise() has already stripped the high bit from caller input, so
            // any byte >= 0x80 we see on the way back out is one we set here.
            *ip |= 0x80;
        }
        ip++;
    }
    if (!str_replace_into(target, MAXSTRLEN - strlen(comment), needle, replacement, ignoresurround))
        str_replace_toolong = 1; // the line is as it was
    if (comment[0] == '\'')
        strcat(target, comment); // fits: the limit above kept room for it
    for (ip = target; *ip; ip++)
        *ip &= 0x7F;
}

/********************************************************************************************************************************************
 routines for evaluating expressions
 the main functions are getnumber(), getinteger() and getstring()
********************************************************************************************************************************************/

// A convenient way of evaluating an expression
// it takes two arguments:
//     p = pointer to the expression in memory (leading spaces will be skipped)
//     t = pointer to the type
//         if *t = T_STR or T_NBR or T_INT will throw an error if the result is not the correct type
//         if *t = T_NOTYPE it will not throw an error and will return the type found in *t
// it returns with a void pointer to a float, integer or string depending on the value returned in *t
// this will check that the expression is terminated correctly and throw an error if not
void __not_in_flash_func (*DoExpression)(unsigned char *p, int *t)
{
    static MMFLOAT f;
    static long long int i64;
    static unsigned char *s;

    evaluate(p, &f, &i64, &s, t, false);
    if (*t & T_INT)
        return &i64;
    if (*t & T_NBR)
        return &f;
    if (*t & T_STR)
        return s;

    error("Internal fault 1(sorry)");
    return NULL; // to keep the compiler happy
}

// evaluate an expression.  p points to the start of the expression in memory
// returns either the float or string in the pointer arguments
// *t points to an integer which holds the type of variable we are looking for
//  if *t = T_STR or T_NBR or T_INT will throw an error if the result is not the correct type
//  if *t = T_NOTYPE it will not throw an error and will return the type found in *t
// this will check that the expression is terminated correctly and throw an error if not.  flags & E_NOERROR will suppress that check
unsigned char MIPS16 __not_in_flash_func (*evaluate)(unsigned char *p, MMFLOAT *fa, long long int *ia, unsigned char **sa, int *ta, int flags)
{
    int o;
    int t = *ta;
    unsigned char *s;
    p = getvalue(p, fa, ia, &s, &o, &t); // get the left hand side of the expression, the operator is returned in o
    while (o != E_END)
        p = doexpr(p, fa, ia, &s, &o, &t); // get the right hand side of the expression and evaluate the operator in o

    // check that the types match and convert them if we can
    if ((*ta & (T_NBR | T_INT)) && t & T_STR)
        StandardError(20);
    if (*ta & T_STR && (t & (T_NBR | T_INT)))
        error("Expected a string");
    if (o != E_END)
        StandardError(2);
    if ((*ta & T_NBR) && (t & T_INT))
        *fa = *ia;
    if ((*ta & T_INT) && (t & T_NBR))
        *ia = FloatToInt64(*fa);
    *ta = t;
    *sa = s;

    // check that the expression is terminated correctly
    if (!(flags & E_NOERROR))
    {
        skipspace(p);
        if (!(*p == 0 || *p == ',' || *p == ')' || *p == '\''))
            error("Expression syntax");
    }
    return p;
}

// evaluate an expression to get a number
MMFLOAT __not_in_flash_func(getnumber)(unsigned char *p)
{
    int t = T_NBR;
    MMFLOAT f;
    long long int i64;
    unsigned char *s;
    evaluate(p, &f, &i64, &s, &t, false);
    if (t & T_INT)
        return (MMFLOAT)i64;
    return f;
}

// evaluate an expression and return a 64 bit integer
long long int __not_in_flash_func(getinteger)(unsigned char *p)
{
    int t = T_INT;
    MMFLOAT f;
    long long int i64;
    unsigned char *s;

    evaluate(p, &f, &i64, &s, &t, false);
    if (t & T_NBR)
        return FloatToInt64(f);
    return i64;
}
MMFLOAT getfloat(unsigned char *p, MMFLOAT min, MMFLOAT max)
{
    int t = T_NBR;
    MMFLOAT f;
    long long int i64;
    unsigned char *s;

    evaluate(p, &f, &i64, &s, &t, false);
    if (t & T_INT)
        f = (MMFLOAT)i64;
    if (f < min || f > max)
        error("& is invalid (valid is & to &)", f, min, max);
    return f;
}
// evaluate an expression and return an integer
// this will throw an error is the integer is outside a specified range
// this will correctly round the number if it is a fraction of an integer
long long int __not_in_flash_func(getint)(unsigned char *p, long long int min, long long int max)
{
    long long int i;
    int t = T_INT;
    MMFLOAT f;
    long long int i64;
    unsigned char *s;
    evaluate(p, &f, &i64, &s, &t, false);
    if (t & T_NBR)
        i = FloatToInt64(f);
    else
        i = i64;
    if (i < min || i > max)
        error("~ is invalid (valid is ~ to ~)", i, min, max);
    return i;
}

// evaluate an expression to get a string
unsigned char __not_in_flash_func (*getstring)(unsigned char *p)
{
    int t = T_STR;
    MMFLOAT f;
    long long int i64;
    unsigned char *s;

    evaluate(p, &f, &i64, &s, &t, false);
    return s;
}

// evaluate an expression to get a string using the C style for a string
// as against the MMBasic style returned by getstring()
unsigned char __not_in_flash_func (*getCstring)(unsigned char *p)
{
    unsigned char *tp;
    tp = GetTempStrMemory();   // this will last for the life of the command
    Mstrcpy(tp, getstring(p)); // get the string and save in a temp place
    MtoC(tp);                  // convert to a C style string
    return tp;
}
// a string whose text's backslashes are its own (a regular expression): OPTION ESCAPE does not apply to it, but does in a
// FUNCTION that it calls
unsigned char *RawString(unsigned char *p)
{
    uint64_t was = EscapeOff;
    EscapeOff |= LEVELBIT;
    p = getstring(p);
    EscapeOff = was;
    return p;
}
unsigned char *getFstring(unsigned char *p)
{
    return Fstring(getstring(p));
}
unsigned char *Fstring(unsigned char *s) // the same for a string's value
{
    unsigned char *tp;
    tp = GetTempStrMemory(); // this will last for the life of the command
    Mstrcpy(tp, s);			 // get the string and save in a temp place
    for (int i = 1; i <= *tp; i++)
        if (tp[i] == '\\')
            tp[i] = '/';
    if ((mytoupper(tp[1]) == 'A' || mytoupper(tp[1]) == 'B' || mytoupper(tp[1]) == 'C') && tp[2] == ':' && !(tp[3] == '/'))
    {
        if (tp[0] >= MAXSTRLEN) // no room for the '/': it went one byte past the buffer and the length wrapped to 0
            error("Pathname too long");
        memmove(&tp[4], &tp[3], tp[0] - 2);
        tp[3] = '/';
        tp[0]++;
    }
    MtoC(tp);
    // Reject characters that are illegal in a FAT filename. ':' is the worst offender:
    // FatFS misparses an embedded colon (e.g. the HH:MM:SS from DateTime$) as a drive
    // separator and returns the misleading "invalid drive number". A legal drive prefix
    // (A:/B:/C:) and a serial-port spec (COMn:) are skipped first; '*' and '?' are left
    // alone for DIR/FILES wildcard patterns; '/' '\' are path separators.
    {
        unsigned char *q = tp;
        if ((mytoupper(q[0]) == 'A' || mytoupper(q[0]) == 'B' || mytoupper(q[0]) == 'C') && q[1] == ':')
            q += 2; // drive prefix (already normalised to "X:/...")
#if defined(PICOMITEBTH) || defined(PICOMITEHDMIBTH)
        else if (mytoupper(q[0]) == 'C' && mytoupper(q[1]) == 'O' && mytoupper(q[2]) == 'M' &&
                 q[3] >= '1' && q[3] <= '7' && q[4] == ':') // COM7 = the Bluetooth serial device
#else
        else if (mytoupper(q[0]) == 'C' && mytoupper(q[1]) == 'O' && mytoupper(q[2]) == 'M' &&
                 q[3] >= '1' && q[3] <= '6' && q[4] == ':')
#endif
            q += 5; // serial port spec COMn: (handled by OPEN, not a filename)
#ifdef LOADER
        else if (mem_equal(q, (unsigned char *)"LPT1:", 5))
            return tp; // the printer: the rest is printer.app's options (misc/Lpt.c)
#endif
        for (; *q; q++)
            if (*q == ':' || *q == '"' || *q == '<' || *q == '>' || *q == '|')
                error("Invalid character in filename");
    }
    if (strlen((char *)tp) >= FF_MAX_LFN) // the path buffers are char[FF_MAX_LFN]: 63 characters, or 127 on the RP2350
        error("Filename > % characters", FF_MAX_LFN - 1);
    return tp;
}

/* A string's value is a pointer to it, its variable's own data for a variable, and nothing copies it. So what holds one while
   something else is evaluated must have a copy if that can run a FUNCTION, which may change the variable: s$ + Change$() used
   the changed s$ (Peter, 30 Dec 2026; as the CMM2's). Few expressions do, so the text is looked at first.
   Can the expression at p run a FUNCTION? With an operator before it (o), its right operand only: to a comma, to a bracket
   that closes one before p, or to an operator that is applied after o. With E_END, all of the text at p. A name is taken for a
   FUNCTION as getvalue takes it. A yes too many costs only a copy. */
int MIPS16 CallsFunction(unsigned char *p, int o)
{
    int depth = 0, value = false; // (value: one has been met, so an operator is not a sign)
    while (*p && *p != '\'')
    {
        if (*p == ' ')
        {
            p++;
            continue;
        }
        if (*p >= C_BASETOKEN)
        {
            int type = tokentype(*p);
            if (type & T_FUN)
            { // (the token has the opening bracket)
                if (tokenfunction(*p) == fun_call || tokenfunction(*p) == fun_eval)
                    return true;
                depth++;
            }
            else if (depth == 0 && o != E_END)
            {
                if ((type & T_OPER) && value && tokentbl[o].precedence <= tokentbl[*p - C_BASETOKEN].precedence)
                    return false;
                if (!(type & (T_OPER | T_FNA)))
                    return false; // (THEN, TO...)
            }
            value = !(type & T_OPER);
            p++;
            continue;
        }
        value = true;
        if (*p == '"')
        {
            if ((p = (unsigned char *)strchr((char *)p + 1, '"')) == NULL)
                return false;
        }
        else if (*p == T_VALUE)
        {
            if (*++p == T_WORKEDOUT) // (else Stream.h's: a letter follows it)
                p += 1 + sizeof(long long int);
        }
        else if (isnamestartsym(*p))
        {
            unsigned char *name = p;
            if (issymbol(*p))
                p += symbolsize(*p);
            else
                while (isnamechar(*p))
                    p++;
            if (*p == '$' || *p == '%' || *p == '!')
                p++;
            if (*p == '(' && FindSubFun(name, 1) >= 0)
                return true;
            continue;
        }
        else if (*p == '(')
            depth++;
        else if (*p == ')')
        {
            if (depth-- == 0)
                return false;
        }
        else if (*p == ',' && depth == 0 && o != E_END)
            return false;
        p++;
    }
    return false;
}
/* An argument is worked out when its command comes to it, and a FUNCTION in it can do anything: close the sprite whose size
   the command has just looked up, change the pin it is setting up. So a command that holds such things has its values
   worked out first (getcsvalues): if an argument calls a FUNCTION, that and each before it, in their order, and each is
   replaced by its value, as getvalue reads one. Most commands have none, and need no more than the look for it. */
void MIPS16 ArgsFirst(unsigned char **argv, int argc, unsigned int not)
{
    int last, i;
    unsigned char *v;
    for (last = argc & 1 ? argc - 1 : argc - 2; last >= 0; last -= 2)
        if (!(last < 32 && (not & ARG_LEAVE(last / 2))) && CallsFunction(argv[last], E_END))
            break;
    if (last < 0 || *argv[0] == ',') // (with no first argument the comma is argv[0], and the places are others)
        return;
    v = GetTempMainMemory((last / 2 + 1) * (4 + sizeof(long long int)));
    for (i = 0; i <= last; i += 2, v += 4 + sizeof(long long int))
    {
        MMFLOAT f;
        long long int i64;
        unsigned char *s, *p = argv[i];
        int t = T_NOTYPE;
        if (*p == '#')
            p++;
        if (*p == 0 || codecheck(p) == 0 || strspn((char *)p, "0123456789.") == strlen((char *)p)) // (GP5 and 27 are no values to work out)
            continue;
        if ((i < 32 && ((not & ARG_LEAVE(i / 2)) || ((not & ARG_WORD(i / 2)) && !CallsFunction(p, E_END)))))
            continue;
        evaluate(p, &f, &i64, &s, &t, false);
        if (!(t & (T_NBR | T_INT | T_STR)))
            continue; // (a structure)
        if ((t & T_STR) && i < last)
        { // (a variable's own, which a later FUNCTION may change)
            unsigned char *copy = GetTempStrMemory();
            Mstrcpy(copy, s);
            s = copy;
        }
        v[0] = T_VALUE;
        v[1] = T_WORKEDOUT;
        v[2] = t & (T_NBR | T_INT | T_STR);
        if (t & T_NBR)
            memcpy(v + 3, &f, sizeof(f));
        else if (t & T_INT)
            memcpy(v + 3, &i64, sizeof(i64));
        else
            memcpy(v + 3, &s, sizeof(s));
        v[3 + sizeof(long long int)] = 0;
        argv[i] = v;
    }
}
// the value at p that ArgsFirst has put there; returns the byte after it
unsigned char *WorkedOut(unsigned char *p, MMFLOAT *fa, long long int *ia, unsigned char **sa, int *ta)
{
    if (p[1] != T_WORKEDOUT)
        SyntaxError();
    *ta = p[2];
    if (p[2] & T_NBR)
        memcpy(fa, p + 3, sizeof(*fa));
    else if (p[2] & T_INT)
        memcpy(ia, p + 3, sizeof(*ia));
    else
        memcpy(sa, p + 3, sizeof(*sa));
    return p + 3 + sizeof(long long int);
}
// the string s, as a copy if the expression at p can run a FUNCTION (CallsFunction). The last temporary string made is no
// variable's, and stays as it is, if this level made it: one of a lower level can be the result of the FUNCTION that is
// running, F$, which is a variable to its statements
static unsigned char *__attribute__((noinline)) StringCopied(unsigned char *s, unsigned char *p, int o)
{
    extern int g_StrTmpIndex; // (Memory.c)
    unsigned char *copy;
    if (g_StrTmpIndex > 0 && s == (unsigned char *)g_StrTmp[g_StrTmpIndex - 1] && g_StrTmpLocalIndex[g_StrTmpIndex - 1] >= g_LocalIndex)
        return s;
    if (!CallsFunction(p, o))
        return s;
    copy = GetTempStrMemory(); // this will last for the life of the command
    Mstrcpy(copy, s);
    return copy;
}
// the same: most expressions have no bracket before they end, and need no more than this look
unsigned char *__attribute__((noinline)) StringKept(unsigned char *s, unsigned char *p, int o)
{
    unsigned char *q = p;
    for (int value = false; *q; q++)
    {
        if (*q >= C_BASETOKEN)
        {
            int c = *q - C_BASETOKEN;
            if (value && o != E_END && (!(tokentbl[c].type & T_OPER) || tokentbl[o].precedence <= tokentbl[c].precedence))
                return s;
            return StringCopied(s, p, o);
        }
        if (*q == '(')
            return StringCopied(s, p, o);
        if (*q == '"')
            while (*++q != '"')
                if (*q == 0)
                    return s;
        if (*q != ' ')
            value = true;
    }
    return s;
}
// getstring(argv[i]), whatever a FUNCTION in the arguments after it does to its variable
unsigned char *MIPS16 argstringkept(unsigned char *s, unsigned char **argv, int argc, int i)
{
    unsigned char *kept = s;
    for (i += 2; i < argc && kept == s; i += 2)
        kept = StringKept(s, argv[i], E_END);
    return kept;
}
unsigned char *MIPS16 getstringkept(unsigned char **argv, int argc, int i)
{
    return argstringkept(getstring(argv[i]), argv, argc, i);
}

// recursively evaluate an expression observing the rules of operator precedence
/* PICOMITEMIN must NOT use MIPS64 (-O3) here: on the RP2040 (Cortex-M0+,
   arm-none-eabi GCC) -O3 miscompiles doexpr/getvalue - symptom was PIO READ
   results never changing in a running BASIC program (V6.03.00RC17). MIN was
   the only RP2040 build compiling these two functions at -O3; the RP2350
   builds use -O3 safely (M33 codegen). -O2 (MIPS32) is fine and keeps MIN's
   faster-than--Os interpreter hot path. */
#if defined(rp2350)
unsigned char MIPS64 __not_in_flash_func (*doexpr)(unsigned char *p, MMFLOAT *fa, long long int *ia, unsigned char **sa, int *oo, int *ta)
#elif defined(PICOMITEMIN)
unsigned char MIPS32 __not_in_flash_func (*doexpr)(unsigned char *p, MMFLOAT *fa, long long int *ia, unsigned char **sa, int *oo, int *ta)
#else
unsigned MIPS16 char __not_in_flash_func (*doexpr)(unsigned char *p, MMFLOAT *fa, long long int *ia, unsigned char **sa, int *oo, int *ta)
#endif
{
    MMFLOAT fa1, fa2;
    long long int ia1, ia2;
    int o1, o2;
    int t1, t2;
    unsigned char *sa1, *sa2;
    struct s_tokentbl *op; // Cache the operator table entry
    int op_type;

    TestStackOverflow(); // throw an error if we have overflowed the PIC32's stack

    fa1 = *fa;
    ia1 = *ia;
    sa1 = *sa;
    t1 = TypeMask(*ta);
    o1 = *oo;

    if (t1 & T_STR)
        sa1 = StringKept(sa1, p, o1); // (a string is where its variable has it: see CallsFunction)
    p = getvalue(p, &fa2, &ia2, &sa2, &o2, &t2);

    while (1)
    {
        if (o2 == E_END || tokentbl[o1].precedence <= tokentbl[o2].precedence)
        {
            // Cache the operator table entry to avoid repeated lookups
            op = (struct s_tokentbl *)&tokentbl[o1];
            op_type = op->type;

            if ((t1 & T_STR) != (t2 & T_STR))
                error("Incompatible types in expression");

            targ = op_type & (T_NBR | T_INT);

            if (targ == T_NBR)
            { // if the operator does not work with ints convert the args to floats
                if (t1 & T_INT)
                {
                    fa1 = ia1;
                    t1 = T_NBR;
                }
                if (t2 & T_INT)
                {
                    fa2 = ia2;
                    t2 = T_NBR;
                }
            }
            else if (targ == T_INT)
            { // if the operator does not work with floats convert the args to ints
                if (t1 & T_NBR)
                {
                    ia1 = FloatToInt64(fa1);
                    t1 = T_INT;
                }
                if (t2 & T_NBR)
                {
                    ia2 = FloatToInt64(fa2);
                    t2 = T_INT;
                }
            }
            else // targ == (T_NBR | T_INT)
            {    // if the operator will work with both floats and ints
                if ((t1 & T_NBR) && (t2 & T_INT))
                {
                    fa2 = ia2;
                    t2 = T_NBR;
                }
                else if ((t1 & T_INT) && (t2 & T_NBR))
                {
                    fa1 = ia1;
                    t1 = T_NBR;
                }
            }

            if (!(op_type & T_OPER) || !(op_type & t1))
            {
                error("Invalid operator");
            }

            // Setup args for operator function
            farg1 = fa1;
            farg2 = fa2;
            sarg1 = sa1;
            sarg2 = sa2;
            iarg1 = ia1;
            iarg2 = ia2;
            targ = t1;

            op->fptr(); // call the operator function

            *fa = fret;
            *ia = iret;
            *sa = sret;
            *oo = o2;
            *ta = targ;
            return p;
        }
        // the next operator has a higher precedence, recursive call to evaluate it
        else
            p = doexpr(p, &fa2, &ia2, &sa2, &o2, &t2);
    }
}
// a unary minus's value raised by the powers that follow it, left to right as doexpr applies them, before it is
// negated: -2^2 is -(2^2), as in mathematics and most languages (issue #96).
static unsigned char *__attribute__((noinline)) NegPowers(unsigned char *p, MMFLOAT *f, long long int *i64, unsigned char **s, int *ro, int *t)
{
    while (*ro == opPOWER)
        p = doexpr(p, f, i64, s, ro, t);
    return p;
}
// Inline macro to save results - eliminates repeated code
#define SAVE_RESULTS() \
    do                 \
    {                  \
        *fa = f;       \
        *ia = i64;     \
        *sa = s;       \
        *ta = t;       \
        *oo = ro;      \
    } while (0)
// get a value, either from a constant, function or variable
// also returns the next operator to the right of the value or E_END if no operator
#if WEBRP2040
unsigned char MIPS16 *getvalue(unsigned char *p, MMFLOAT *fa, long long int *ia, unsigned char **sa, int *oo, int *ta)
{
#else
/* See doexpr above: -O3 (MIPS64) miscompiles on the RP2040 M0+ - PICOMITEMIN
   uses MIPS32 (-O2) instead; -O3 stays for the RP2350 builds only. */
#if defined(rp2350)
unsigned char MIPS64 __not_in_flash_func (*getvalue)(unsigned char *p, MMFLOAT *fa, long long int *ia, unsigned char **sa, int *oo, int *ta)
#elif defined(PICOMITEMIN)
unsigned char MIPS32 __not_in_flash_func (*getvalue)(unsigned char *p, MMFLOAT *fa, long long int *ia, unsigned char **sa, int *oo, int *ta)
#else
unsigned char MIPS16 __not_in_flash_func (*getvalue)(unsigned char *p, MMFLOAT *fa, long long int *ia, unsigned char **sa, int *oo, int *ta)
#endif
{
#endif
    MMFLOAT f = 0;
    long long int i64 = 0;
    unsigned char *s = NULL;
    int t = T_NOTYPE;
    unsigned char *tp, *p1, *p2;
    int i, ro;
    unsigned char c;

    TestStackOverflow();

    skipspace(p);
    c = *p;

    if (c >= C_BASETOKEN)
    {
        // Unified unary operator handling
        if (c <= 131)
        {
            void (*op_type)(void) = tokenfunction(c);

            if (op_type == op_not || op_type == op_inv ||
                op_type == op_subtract || op_type == op_add)
            {
                p++;
                t = T_NOTYPE;
                p = getvalue(p, &f, &i64, &s, &ro, &t);

                // Handle each operator
                if (op_type == op_not)
                {
                    if (t & T_NBR)
                        f = (f != 0) ? 0 : 1;
                    else if (t & T_INT)
                        i64 = (i64 != 0) ? 0 : 1;
                    else
                        StandardError(20);
                }
                else if (op_type == op_inv)
                {
                    if (t & T_NBR)
                        i64 = FloatToInt64(f);
                    else if (!(t & T_INT))
                        StandardError(20);
                    i64 = ~i64;
                    t = T_INT;
                }
                else if (op_type == op_subtract)
                {
                    if (ro == opPOWER)
                        p = NegPowers(p, &f, &i64, &s, &ro, &t); // -2^2 is -(2^2)
                    if (t & T_NBR)
                        f = -f;
                    else if (t & T_INT)
                        i64 = -i64;
                    else
                        StandardError(20);
                }
                // op_add: no modification needed

                skipspace(p);
                SAVE_RESULTS();
                return p;
            }
        }

        // Function handling
        if (tokentype(c) & (T_FUN | T_FNA))
        {
            int tmp;
            tp = p;

            if (tokentype(c) & T_FUN)
            {
                p1 = p + 1;
                p = getclosebracket(p);
                p2 = ep = GetTempStrMemory();
                // Use memcpy for bulk copy, spelling out any symbols (see Symbols.h)
                i = p - p1;
                memcpy(p2, p1, i);
                if (!SymAwareFunction(c))
                    for (int k = 0; k < i; k++)
                        if (issymbol(p2[k]))
                        {
                            int n = SymExpand(p2, p1, i, STRINGSIZE - 1);
                            if (n < 0)
                                error("Line is too long");
                            while (n < i)
                                p2[n++] = 0; // a spelling can be shorter than its symbol
                            break;
                        }
            }
            p++;
            tmp = targ = TypeMask(tokentype(*tp));
            tokenfunction (*tp)();
            if ((tmp & targ) == 0)
                error("Internal fault 2(sorry)");
            t = targ;
            f = fret;
            i64 = iret;
            s = sret;
        }
    }
    else
    {
        // Variable or defined function
        if (isnamestartsym(c))
        {
            tp = issymbol(c) ? p + symbolsize(c) : p + 1;
            while (isnamechar(*tp))
                tp++;
            c = *tp;
            if (c == '$' || c == '%' || c == '!')
                tp++;

            i = -1;
            if (*tp == '(')
                i = FindSubFun(p, 1);

            if (i >= 0)
            {
                unsigned char *SaveCurrentLinePtr = CurrentLinePtr;
                DefinedSubFun(true, p, i, &f, &i64, &s, &t);
                CurrentLinePtr = SaveCurrentLinePtr;
                // (an array function's result is rejected inside FunArrayReturn
                // because this expression context never sanctions it)
            }
            else
            {
                s = (unsigned char *)findvar(p, V_FIND);
#ifdef STRUCTENABLED
                // For struct member access, use the member type
                if (g_StructMemberType != 0)
                {
                    t = TypeMask(g_StructMemberType);
                    g_ExprStructType = (g_StructMemberType & T_STRUCT) ? g_StructMemberSize : -1; // a nested member carries its own type
                }
                else if (VREC(g_VarIndex)->type & T_STRUCT)
                {
                    // Whole struct variable - return struct type for assignment
                    t = T_STRUCT;
                    g_ExprStructType = (int)VREC(g_VarIndex)->size; // Store struct type index
                    // s already points to struct data from findvar
                }
                else
                {
                    t = TypeMask(VREC(g_VarIndex)->type);
                    g_ExprStructType = -1;
                }
#else
                t = TypeMask(VREC(g_VarIndex)->type);
#endif
                if (t & T_NBR)
                    f = (*(MMFLOAT *)s);
                if (t & T_INT)
                    i64 = (*(long long int *)s);
            }
            // Fast path: for a plain scalar reference (no '(' array index,
            // no '.' struct member, no trailing space) the lookahead pointer
            // tp already points to the byte just past the variable name and
            // its suffix.  Avoid calling skipvar() which would walk the name
            // a third time.  Fall through to skipvar() for arrays, struct
            // member access, or anything else that requires bracket / dot
            // handling.
            if (*tp != '(' && *tp != ' '
#ifdef STRUCTENABLED
                && *tp != '.'
#endif
            )
                p = tp;
            else
                p = skipvar(p, false);
        }
        // Numeric constant
        else if (IsDigitinline(c) || c == '.')
        {
            char ts[31], *tsp = ts;
            int isi64 = true, isf = true;
            long long int scale = 0;

            // First character
            if (c == '.')
            {
                isi64 = false;
                scale = 1;
            }
            else
            {
                i64 = (c - '0');
            }
            *tsp++ = c;
            p++;

            // Optimized digit parsing
            while (ISNUMCHAR(*p) && (tsp - ts) < 30)
            {
                c = *p;
                if (c >= '0' && c <= '9')
                {
                    i64 = i64 * 10 + (c - '0');
                    if (scale)
                        scale *= 10;
                }
                else if (c == '.')
                {
                    isi64 = false;
                    scale = 1;
                }
                else
                {
                    unsigned char uc = mytoupper(c);
                    if (uc == 'E' || c == '-' || c == '+')
                    {
                        isi64 = false;
                        isf = false;
                    }
                }
                *tsp++ = c;
                p++;
            }
            *tsp = 0;

            if (isi64)
            {
                t = T_INT;
            }
            else if (isf && (tsp - ts) < 18)
            {
                f = (MMFLOAT)i64 / (MMFLOAT)scale;
                t = T_NBR;
            }
            else
            {
                f = (MMFLOAT)fast_strtod(ts);
                t = T_NBR;
            }
        }
        // Based integer constants (&H, &O, &B)
        else if (c == '&')
        {
            p++;
            i64 = 0;
            c = mytoupper(*p++);

            if (c == 'H')
            {
                while (isxdigit(*p))
                {
                    c = *p++;
                    i64 = (i64 << 4) | ((c >= 'A' && c <= 'F') ? c - 'A' + 10 : (c >= 'a' && c <= 'f') ? c - 'a' + 10
                                                                                                       : c - '0');
                }
            }
            else if (c == 'O')
            {
                while (*p >= '0' && *p <= '7')
                    i64 = (i64 << 3) | (*p++ - '0');
            }
            else if (c == 'B')
            {
                while (*p == '0' || *p == '1')
                    i64 = (i64 << 1) | (*p++ - '0');
            }
            else
            {
                error("Type prefix");
            }
            t = T_INT;
        }
        // Bracketed expression
        else if (c == '(')
        {
            p++;
            p = evaluate(p, &f, &i64, &s, &t, true);
            if (*p != ')')
                error("No closing bracket");
            p++;
        }
        // String constant with escape sequences
        else if (c == '"')
        {
            p++;
            p1 = s = GetTempStrMemory();
            tp = (unsigned char *)strchr((char *)p, '"');

            if (OptionEscape && !OffHere(&EscapeOff))
            {
                int toggle = 0;
                while (p != tp)
                {
                    c = *p;
                    if (c == '\\' && tp > p + 1)
                        toggle ^= 1;

                    if (toggle)
                    {
                        p++;
                        c = *p;

                        // Octal escape \ddd
                        if (c >= '0' && c <= '9' && isdigit(p[1]) && isdigit(p[2]))
                        {
                            i = (c - 48) * 100 + (p[1] - 48) * 10 + (p[2] - 48);
                            p += 3;
                            if (i == 0)
                                StandardErrorParamS(46, "$");
                            *p1++ = i;
                        }
                        // Hex escape \&hh
                        else if (c == '&' && isxdigit(p[1]) && isxdigit(p[2]))
                        {
                            p++;
                            c = *p++;
                            i = ((c >= 'A' && c <= 'F') ? c - 'A' + 10 : (c >= 'a' && c <= 'f') ? c - 'a' + 10
                                                                                                : c - '0')
                                << 4;
                            c = *p++;
                            i |= (c >= 'A' && c <= 'F') ? c - 'A' + 10 : (c >= 'a' && c <= 'f') ? c - 'a' + 10
                                                                                                : c - '0';
                            if (i == 0)
                                StandardErrorParamS(46, "$");
                            *p1++ = i;
                        }
                        // Single character escapes
                        else
                        {
                            static const char escape_chars[] = "\\abefnqrtv";
                            static const char escape_values[] = {
                                '\\', '\a', '\b', '\e', '\f', '\n', '"', '\r', '\t', '\v'};
                            const char *found = strchr(escape_chars, c);
                            if (found)
                                *p1++ = escape_values[found - escape_chars];
                            else
                                *p1++ = c;
                            p++;
                        }
                        toggle = 0;
                    }
                    else
                    {
                        *p1++ = *p++;
                    }
                }
            }
            else
            {
                // Fast path when no escape processing needed
                i = tp - p;
                memcpy(p1, p, i);
                p1 += i;
                p = tp;
            }
            p++;
            CtoM(s);
            t = T_STR;
        }
        else if (c == T_VALUE) // a value already worked out: ArgsFirst's, or one Route B's compiled code has spliced in (Stream.h)
#ifdef rp2350
            p = RBSpliceValue(p, &f, &i64, &s, &t);
#else
            p = WorkedOut(p, &f, &i64, &s, &t);
#endif
        else
        {
            SyntaxError();
            ;
        }
    }

    skipspace(p);
    *fa = f;
    *ia = i64;
    *sa = s;
    *ta = t;

    // Get next operator
    c = *p;
    if (tokentype(c) & T_OPER)
    {
        *oo = c - C_BASETOKEN;
        p++;
    }
    else
    {
        *oo = E_END;
    }

    return p;
}
// search through program memory looking for a line number. Stops when it has a matching or larger number
// returns a pointer to the T_NEWLINE token or a pointer to the two zero characters representing the end of the program
// (the walk, for a line the index does not have: in flash, and not inlined into findline in RAM)
static __attribute__((noinline)) unsigned char MIPS16 *findline_walk(int nbr, int mustfind)
{
    unsigned char *p;
    unsigned char *next;
    int i, j = 0;
    p = ProgMemory;
    next = LibMemory;
    if (LibPresent())
    {
        if (CurrentLinePtr >= LibMemory && CurrentLinePtr <= LibMemory + MAX_PROG_SIZE)
        {
            p = LibMemory;
            next = ProgMemory;
        }
    }
    while (1)
    {
        if (p[0] == 0 && p[1] == 0)
        {

            if (LibPresent())
            {
                if (j == 0)
                {
                    j = 1;
                    p = next;
                }
                else
                {
                    i = MAXLINENBR;
                    break;
                }
            }
            else
            {
                i = MAXLINENBR;
                break;
            }
        }

        if (p[0] == T_NEWLINE)
        {
            // Phase B: peek for T_LINENBR immediately after the newline
            // header.  If it matches, return pointing at the T_LINENBR
            // (matches the legacy break behaviour).  Otherwise jump to
            // the next line via the skip byte when valid.
            unsigned char skip = p[1];
            if (p[T_NEWLINE_HDR] == T_LINENBR)
            {
                i = (p[T_NEWLINE_HDR + 1] << 8) | p[T_NEWLINE_HDR + 2];
                if (mustfind)
                {
                    if (i == nbr)
                    {
                        p += T_NEWLINE_HDR;
                        break;
                    }
                }
                else
                {
                    if (i >= nbr)
                    {
                        p += T_NEWLINE_HDR;
                        break;
                    }
                }
            }
            if (skip >= 3 && skip != T_NEWLINE_SKIP_NONE && skip != 0xFF)
            {
                p += skip;
                continue;
            }
            // skip byte unavailable - fall back to structural byte scan
            p += T_NEWLINE_HDR;
            continue;
        }

        if (p[0] == T_LINENBR)
        {
            i = (p[1] << 8) | p[2];
            if (mustfind)
            {
                if (i == nbr)
                    break;
            }
            else
            {
                if (i >= nbr)
                    break;
            }
            p += 3;
            continue;
        }

        if (p[0] == T_LABEL)
        {
            p += p[1] + 2;
            continue;
        }

        p++;
    }
    if (mustfind && i != nbr)
        error("Line number");
    return p;
}

// a line by its number: a target the index has (see LineTargets) is found in
// RAM straight away, anything else by the walk
unsigned char __not_in_flash_func (*findline)(int nbr, int mustfind)
{
    unsigned char *p;
    if (mustfind && NameIndex != NULL && (p = LineFind(nbr)) != NULL)
        return p;
    return findline_walk(nbr, mustfind);
}
// The line (its T_NEWLINE) of the label at labelptr (a symbol or text), from the
// name index; an error if there is none.  A label is global: one name, one line,
// in the library or the program.
static unsigned char *findlabel_text(unsigned char *labelptr, int noerror)
{
    unsigned char name[MAXVARLEN];
    const unsigned char *lv;
    struct s_nameslot *s;
    int ll, i;
    if (labelptr == NULL)
        return NULL;
    NameView(labelptr, &lv, &ll);
    if (ll == 0)
    {
        lv = labelptr;
        ll = 1;
    }
    if (ll >= MAXVARLEN) // a label is at most 31 characters (the manual)
    {
        if (noerror)
            return NULL;
        error("Label too long");
    }
    for (i = 0; i < ll; i++)
        name[i] = mytoupper(lv[i]);
    if ((s = NameFind(name, ll, NameHash(name, ll), 1 << NK_LABEL)) == NULL)
    {
        if (noerror)
            return NULL;
        error("Cannot find label");
    }
    return (unsigned char *)s->target;
}

// the line of a label, or NULL when there is no label of that name (findlabel() raises "Cannot find label")
unsigned char *LabelFind(unsigned char *labelptr)
{
    return findlabel_text(labelptr, true);
}

// A symbol remembers the label of its name (see Symbols.h)
unsigned char *findlabel(unsigned char *labelptr)
{
    int k;
    if (labelptr != NULL && issymbol(*labelptr) && (k = SymCanonAt(labelptr)) >= 0)
    {
        if (SymCold[k].labind == NULL)
            SymCold[k].labind = findlabel_text(labelptr, false); // (an error if there is no such label)
        return SymCold[k].labind;
    }
    return findlabel_text(labelptr, false);
}

// count the number of lines up to and including the line pointed to by the argument
// used for error reporting in programs that do not use line numbers
int MIPS16 CountLines(unsigned char *target)
{
    unsigned char *p;
    int cnt;

    p = ProgMemory;
    if (ProgMemory[0] == T_NEWLINE && ProgMemory[T_NEWLINE_HDR] == '\'' && ProgMemory[T_NEWLINE_HDR + 1] == '#')
        cnt = -1;
    else
        cnt = 0;

    while (1)
    {
        if (*p == 0xff || (p[0] == 0 && p[1] == 0)) // end of the program
            return cnt;

        if (*p == T_NEWLINE)
        {
            // Phase B: jump line-by-line using the skip byte when valid.
            unsigned char skip = p[1];
            cnt++;
            if (skip >= 3 && skip != T_NEWLINE_SKIP_NONE && skip != 0xFF)
            {
                if (p + skip >= target)
                    return cnt;
                p += skip;
                continue;
            }
            p += T_NEWLINE_HDR; // fallback: structural scan
            if (p >= target)
                return cnt;
            continue;
        }

        if (*p == T_LINENBR)
        {
            p += 3; // and step over the line number
            continue;
        }

        if (*p == T_LABEL)
        {
            p += p[1] + 2; // still looking! skip over the label
            continue;
        }

        if (p++ > target)
            return cnt;
    }
}

/********************************************************************************************************************************************
routines for storing and manipulating variables
********************************************************************************************************************************************/

#ifdef STRUCTENABLED
/***********************************************************************************************
 * FUNCTION: ValidateStructParam() - Validate and setup a struct parameter (NOT in RAM)
 *
 * Called from DefinedSubFun when a struct parameter is being passed.
 * Returns 1 if handled (caller should continue to next param), 0 if not a struct case.
 ***********************************************************************************************/
#ifdef rp2350
int ValidateStructParam(int varIndex, int argVarIndex, void *argval_s, int argtype, unsigned char *argname, int argStructIdx)
#else
int MIPS16 ValidateStructParam(int varIndex, int argVarIndex, void *argval_s, int argtype, unsigned char *argname, int argStructIdx)
#endif
{
    // Check if definition expects a struct
    if (!(VREC(varIndex)->type & T_STRUCT))
        return 0; // Not a struct parameter

    // Structs are always passed by reference (like arrays)
    if (!(argtype & T_PTR))
    {
        error("Expected a structure variable: $", argname);
    }

    // Verify caller provided a struct: the argument's own type (a nested member's, say), not its base variable's
    if (argStructIdx < 0)
        error("Expected a structure variable: $", argname);

    // Check struct types match (the type's index)
    if (VREC(varIndex)->size != argStructIdx)
        error("Structure type mismatch: $", argname);

    // Free any memory allocated for local struct (findvar allocates memory)
    if (VREC(varIndex)->val.s != NULL)
    {
        FreeMemorySafe((void **)&VREC(varIndex)->val.s);
    }

    // Set up pointer to caller's struct data
    VREC(varIndex)->val.s = argval_s;
    VREC(varIndex)->type |= T_PTR; // Mark as pointer so ClearVars won't free it

    // Only copy dimensions if this is a whole array being passed (e.g., "arr()")
    // NOT when passing a single array element (e.g., "arr(1)")
    // Detect by checking if the argument has empty parentheses or an index
    if (DimIsAllocated(RAW_DIM((*VREC(argVarIndex)), 0)))
    {
        unsigned char *paren = (unsigned char *)strchr((char *)argname, '(');
        int is_whole_array = 0;
        if (paren)
        {
            paren++;
            skipspace(paren);
            if (*paren == ')')
            {
                is_whole_array = 1; // Empty parens = whole array
            }
        }
        if (is_whole_array)
        {
            for (int j = 0; j < MAXDIM; j++)
                RAW_DIM((*VREC(varIndex)), j) = RAW_DIM((*VREC(argVarIndex)), j);
        }
        // If not whole array, dims stay at 0 (single element)
    }

    return 1; // Handled
}

/***********************************************************************************************
 * FUNCTION: CopyStructReturn() - Copy struct return value to temp memory (NOT in RAM)
 *
 * Called from DefinedSubFun when returning a struct from a function.
 * Copies struct data to temporary memory so it survives ClearVars.
 ***********************************************************************************************/
#ifdef rp2350
unsigned char *CopyStructReturn(void *struct_data, int struct_type_idx, int *out_struct_type)
#else
unsigned char MIPS16 *CopyStructReturn(void *struct_data, int struct_type_idx, int *out_struct_type)
#endif
{
    int struct_size = g_structtbl[struct_type_idx]->total_size;

    g_LocalIndex--; // allocate at caller's level
    unsigned char *temp_struct = GetTempMemory(struct_size);
    g_LocalIndex++;

    memcpy(temp_struct, struct_data, struct_size);
    *out_struct_type = struct_type_idx;

    return temp_struct;
}

/***********************************************************************************************
 * FUNCTION: ResolveStructMember() - Resolve struct member access (NOT in RAM for size savings)
 *
 * This unified function handles all struct member resolution:
 *   - Simple struct: point.x
 *   - Struct array element: points(0).x
 *   - Nested structs: point.nested.x
 *   - Array members: point.coords(0)
 *   - Complex paths: points(0).nested(1).values(2)
 *
 * Parameters:
 *   struct_ptr     - pointer to the base struct data
 *   struct_idx     - index into g_structtbl for the struct type
 *   member_path    - the member path string (e.g., "x" or "nested.member")
 *   pp             - pointer to current parse position (updated on return for array indices)
 *   member_type    - OUTPUT: the type of the final member (T_NBR, T_INT, T_STR, T_STRUCT)
 *
 * Returns: pointer to the member data, or NULL on error
 ***********************************************************************************************/
#ifdef rp2350
void *ResolveStructMember(unsigned char *struct_ptr, int struct_idx, unsigned char *member_path,
                          unsigned char **pp, int *member_type)
#else
void MIPS16 *ResolveStructMember(unsigned char *struct_ptr, int struct_idx, unsigned char *member_path,
                                 unsigned char **pp, int *member_type)
#endif
{
    int total_offset = 0;
    int current_struct_idx = struct_idx;
    unsigned char *current_member = member_path;
    unsigned char *p = *pp;
    int nest_depth = 0;
    unsigned char cont_member[MAXVARLEN + 1]; // the rest of a path read from the program: a local, as an index in the path may resolve another path

    while (1)
    {
        if (++nest_depth > MAX_STRUCT_NEST_DEPTH)
            error("Structure nesting too deep (max %)", MAX_STRUCT_NEST_DEPTH);

        // Extract current member name (up to dot, paren, type suffix, or end)
        unsigned char single_member[MAXVARLEN + 1];
        int single_len = 0;
        while (current_member[single_len] &&
               current_member[single_len] != '.' &&
               current_member[single_len] != '(' &&
               single_len < MAXVARLEN)
        {
            single_member[single_len] = current_member[single_len];
            single_len++;
        }
        single_member[single_len] = 0;

        // Check for next dot in the member path string
        unsigned char *next_dot = NULL;
        if (current_member[single_len] == '.')
        {
            next_dot = &current_member[single_len];
        }

        // Find this member in the current struct
        int m_type, m_offset, m_size;
        short m_dims[MAXDIM] = {0};
        int member_idx = FindStructMember(current_struct_idx, single_member, &m_type, &m_offset, &m_size, m_dims);
        if (member_idx < 0)
            error("Unknown structure member");

        total_offset += m_offset;

        // Determine if there's more to resolve
        skipspace(p);
        int more_to_resolve = (next_dot != NULL);

        // Check if p has array index followed by dot (e.g., nested(1).x)
        if (!more_to_resolve && m_type == T_STRUCT && m_dims[0] != 0 && *p == '(')
        {
            unsigned char *check = getclosebracket(p) + 1; // (strings and function tokens: issue #106)
            skipspace(check);
            if (*check == '.')
                more_to_resolve = 1;
        }

        // Also check for dot directly after member name in p
        if (!more_to_resolve && *p == '.')
        {
            more_to_resolve = 1;
        }

        if (more_to_resolve)
        {
            // More members to resolve - this must be a nested struct
            if (m_type != T_STRUCT)
                error("Not a nested structure");

            // Handle array of nested structs
            if (m_dims[0] != 0)
            {
                skipspace(p);
                if (*p != '(')
                    error("Array of nested structures requires index");

                int nested_struct_size = g_structtbl[m_size]->total_size;

                // Find closing paren
                unsigned char *pstart = p;
                unsigned char *pend = getclosebracket(p) + 1; // (strings and function tokens: issue #106)

                // Copy to local buffer and parse
                unsigned char idx_buf[128];
                int blen = pend - pstart;
                if (blen >= 128)
                    blen = 127;
                memcpy(idx_buf, pstart, blen);
                idx_buf[blen] = 0;

                unsigned char *argptr = idx_buf;
                int mem_dim[MAXDIM] = {0};
                int mem_dnbr;

                getargs(&argptr, MAXDIM * 2, (unsigned char *)"(,");
                if ((argc & 0x01) == 0)
                    error("Dimensions");
                mem_dnbr = argc / 2 + 1;

                for (int ai = 0; ai < argc; ai += 2)
                {
                    MMFLOAT f;
                    long long int in;
                    char *s;
                    int targ = T_NOTYPE;
                    evaluate(argv[ai], &f, &in, (unsigned char **)&s, &targ, false);
                    if (targ == T_NBR)
                        in = FloatToInt32(f);
                    else if (targ == T_INT && in != (int)in)
                        error("Index out of bounds"); // too big for any array: must not wrap to a small index
                    mem_dim[ai / 2] = (int)in;
                }

                // Check dimensions and bounds
                int expected_dims = 0;
                for (int di = 0; di < MAXDIM && m_dims[di] != 0; di++)
                    expected_dims++;
                if (mem_dnbr != expected_dims)
                    error("Wrong number of dimensions");
                for (int di = 0; di < mem_dnbr; di++)
                {
                    if (mem_dim[di] < g_OptionBase || mem_dim[di] > DimUpper(m_dims[di]))
                        error("Index out of bounds");
                }

                // Calculate linear offset
                int linear_idx = mem_dim[0] - g_OptionBase;
                int mult = 1;
                for (int di = 1; di < mem_dnbr; di++)
                {
                    mult *= DimElements(m_dims[di - 1]);
                    linear_idx += (mem_dim[di] - g_OptionBase) * mult;
                }

                total_offset += linear_idx * nested_struct_size;
                p = pend;
            }

            // Move to nested struct
            current_struct_idx = m_size;

            // Get next member from path or from p
            if (next_dot != NULL)
            {
                current_member = next_dot + 1;
            }
            else
            {
                skipspace(p);
                if (*p == '.')
                {
                    p++;
                    // Copy member name from p
                    unsigned char membuf[MAXVARLEN + 1];
                    int ml = 0;
                    p = CopyName(p, membuf, &ml);
                    if (*p == '$' || *p == '%' || *p == '!')
                        p++;
                    // Use static buffer for continuation
                    memcpy(cont_member, membuf, ml + 1);
                    current_member = cont_member;
                }
            }
            continue;
        }

        // Final member - handle array indexing
        int array_offset = 0;
        skipspace(p);

        if (*p == '(')
        {
            if (m_dims[0] == 0)
                error("Not an array member");

            int element_size = m_size;
            if (m_type & T_STR)
                element_size = m_size + 1;
            else if (m_type & T_STRUCT)
            {
                if (m_size < 0 || m_size >= g_structcnt || g_structtbl[m_size] == NULL)
                    error("Invalid structure type index");
                element_size = g_structtbl[m_size]->total_size;
            }

            unsigned char *pstart = p;
            unsigned char *pend = getclosebracket(p) + 1; // (strings and function tokens: issue #106)

            unsigned char idx_buf[128];
            int blen = pend - pstart;
            if (blen >= 128)
                blen = 127;
            memcpy(idx_buf, pstart, blen);
            idx_buf[blen] = 0;

            unsigned char *argptr = idx_buf;
            int mem_dim[MAXDIM] = {0};
            int mem_dnbr;

            getargs(&argptr, MAXDIM * 2, (unsigned char *)"(,");
            if ((argc & 0x01) == 0)
                error("Dimensions");
            mem_dnbr = argc / 2 + 1;

            for (int ai = 0; ai < argc; ai += 2)
            {
                MMFLOAT f;
                long long int in;
                char *s;
                int targ = T_NOTYPE;
                evaluate(argv[ai], &f, &in, (unsigned char **)&s, &targ, false);
                if (targ == T_NBR)
                    in = FloatToInt32(f);
                else if (targ == T_INT && in != (int)in)
                    error("Index out of bounds"); // too big for any array: must not wrap to a small index
                mem_dim[ai / 2] = (int)in;
            }

            // Check dimensions and bounds
            int expected_dims = 0;
            for (int di = 0; di < MAXDIM && m_dims[di] != 0; di++)
                expected_dims++;
            if (mem_dnbr != expected_dims)
                error("Wrong number of dimensions");
            for (int di = 0; di < mem_dnbr; di++)
            {
                if (mem_dim[di] < g_OptionBase || mem_dim[di] > DimUpper(m_dims[di]))
                    error("Index out of bounds");
            }

            // Calculate linear offset
            int linear_idx = mem_dim[0] - g_OptionBase;
            int mult = 1;
            for (int di = 1; di < mem_dnbr; di++)
            {
                mult *= DimElements(m_dims[di - 1]);
                linear_idx += (mem_dim[di] - g_OptionBase) * mult;
            }
            array_offset = linear_idx * element_size;
            p = pend;
        }
        else if (m_dims[0] != 0 && m_type != T_STRUCT)
        {
            error("Array member requires index");
        }

        // Set globals for STRUCT EXTRACT/INSERT/SORT
        g_StructMemberOffset = total_offset;
        g_StructMemberSize = m_size;

        *member_type = m_type;
        *pp = p;
        return (void *)(struct_ptr + total_offset + array_offset);
    }
}

/***********************************************************************************************
 * FUNCTION: FindStructBase() - Find base struct variable by name (NOT in RAM)
 *
 * Searches local and global variables for a struct variable by name.
 * Returns variable index or -1 if not found or not a struct.
 ***********************************************************************************************/
static inline int find_local_slot(const unsigned char *name, int namelen); // (P6 F2, below)
#ifdef rp2350
int FindStructBase(unsigned char *basename, int baselen, int *pvindex)
#else
int MIPS16 FindStructBase(unsigned char *basename, int baselen, int *pvindex)
#endif
{
    int vindex = -1;

    // Calculate hash for base name
    uint32_t hash = FNV_offset_basis;
    for (int i = 0; i < baselen; i++)
    {
        hash ^= basename[i];
        hash *= FNV_prime;
    }

    // Search local variables first: this level's, on the local stack (P6 F2)
    if (g_LocalIndex)
        vindex = find_local_slot(basename, baselen);

    // Search global variables
    if (vindex < 0)
    {
        int GlobalhashIndex = (hash % maxglobalvars) + maxlocalvars;
        int OrigGlobalHash = GlobalhashIndex - 1;
        if (OrigGlobalHash < maxlocalvars)
            OrigGlobalHash += maxglobalvars;

        while (VREC(GlobalhashIndex)->type != T_NOTYPE)
        {
            if (memcmp(VREC(GlobalhashIndex)->name, basename, baselen) == 0 &&
                (baselen == MAXVARLEN || VREC(GlobalhashIndex)->name[baselen] == 0))
            {
                vindex = GlobalhashIndex;
                break;
            }
            GlobalhashIndex++;
            if (GlobalhashIndex >= MAXVARS)
                GlobalhashIndex = maxlocalvars;
            if (GlobalhashIndex == OrigGlobalHash)
                break;
        }
    }

    if (vindex >= 0)
    {
        *pvindex = vindex;
        if (VREC(vindex)->type & T_STRUCT)
            return (int)VREC(vindex)->size; // Return struct type index
    }
    return -1; // Not found or not a struct
}
#endif

// findvar's "Different type already declared", in flash: the name as findvar
// reads it (in capitals), from the symbol at symp when the fast path did not
// read it into name
static void __attribute__((noinline)) FindvarTypeError(unsigned char *symp, unsigned char *name)
{
    unsigned char nm[MAXVARLEN + 1];
    int n;
    if (symp != NULL)
    {
        CopyName(symp, nm, &n);
        for (int k = 0; k < n; k++)
            nm[k] = mytoupper(nm[k]);
        name = nm;
    }
    error("$ Different type already declared", name);
}

// ---------------------------------------------------------------------------
// findvar() internal probe helpers (Phase 1 refactor)
//
// The two helpers below perform the hash-based open-addressing probe of the
// variable table.  They are byte-for-byte semantically equivalent to the
// inlined loops they replace.  They are extracted so that (a) the local and
// global lookup paths are clearly separated and (b) Phase 2 can replace the
// local-variable strategy (frame-stack + linear scan) without touching the
// global code.
//
// Both helpers write the probe's terminal slot index to *out_hashIndex.  On
// "found" the slot at that index contains the matching name; on "miss" it is
// empty (name[0] == 0).  *out_ifree is set to -1 on "found", or to a slot
// suitable for insertion on "miss".
// ---------------------------------------------------------------------------

// P6 F2: the local named name (as findvar holds it, in capitals) at the
// current level: the list walked down from the newest local while the levels
// are not below the current one, passing over a deeper level's (left by an
// error).  Its slot, or -1.
#if defined(rp2350) || defined(PICOMITEMIN)
static inline int __not_in_flash_func(find_local_slot)(const unsigned char *name, int namelen)
#else
static inline int find_local_slot(const unsigned char *name, int namelen)
#endif
{
    for (int k = g_hashlistpointer - 1; k >= 0; k--)
    {
        int lev = g_hashlist[k].level;
        if (lev < g_LocalIndex)
            break; // the frames below this one
        if (lev != g_LocalIndex)
            continue;
        const char *ip = (const char *)name;
        const char *tp = (const char *)VREC(g_hashlist[k].hash)->name;
        if (*ip++ == *tp++)
        { // preliminary quick check
            int j = namelen - 1;
            while (j > 0 && *ip == *tp)
            { // compare each letter
                j--;
                ip++;
                tp++;
            }
            if (j == 0 && (*tp == 0 || namelen == MAXVARLEN))
                return g_hashlist[k].hash; // a matching local at the current level
        }
    }
    return -1;
}

// A variable is complete: count a global now (a local was counted as it was
// pushed, since ClearVars drops every pushed one), and keep g_varcnt, which CSUBs
// read, equal to the two counts.
static inline void VarCounted(int slot)
{
    if (slot >= maxlocalvars)
        g_Globalvarcnt++;
    g_varcnt = g_Globalvarcnt + g_Localvarcnt;
}

// Probe the global portion of the variable table.
// `error_on_wrap` controls whether running the probe all the way around the
// global range raises "Too many global variables".  The two historical call
// sites differ in this regard; parameterising here preserves existing
// behaviour exactly.
#if defined(rp2350) || defined(PICOMITEMIN)
static inline void __not_in_flash_func(probe_global_slot)(const unsigned char *name, int namelen,
                                                          int GlobalhashIndex, int OriginalGlobalHash,
                                                          int error_on_wrap,
                                                          int *out_hashIndex, int *out_ifree)
#else
static inline void probe_global_slot(const unsigned char *name, int namelen,
                                     int GlobalhashIndex, int OriginalGlobalHash,
                                     int error_on_wrap,
                                     int *out_hashIndex, int *out_ifree)
#endif
{
    int globalifree = -1;
    int tmp = -1;

    if (VREC(GlobalhashIndex)->type == T_NOTYPE)
    {
        globalifree = GlobalhashIndex;
    }
    else
    {
        // Every slot at most once.  The walk ends at a slot with no name, and a
        // T_BLOCKED one ('~') is not that, so when every global slot is in use or
        // blocked (possible after ERASE) a name that is not there would be looked
        // for for ever: at level 0 there was no wrap check at all.  Going all the
        // way round means it is not there, and it takes the blocked slot it passed.
        int left = maxglobalvars;
        (void)OriginalGlobalHash;
        while (VREC(GlobalhashIndex)->name[0] != 0)
        {
            const char *ip = (const char *)name;
            char *tp = (char *)VREC(GlobalhashIndex)->name;
            if (VREC(GlobalhashIndex)->type == T_BLOCKED)
                tmp = GlobalhashIndex;
            if (*ip++ == *tp++)
            { // preliminary quick check
                int j = namelen - 1;
                while (j > 0 && *ip == *tp)
                { // compare each letter
                    j--;
                    ip++;
                    tp++;
                }
                if (j == 0 && (*(char *)tp == 0 || namelen == MAXVARLEN))
                {          // found a matching name
                    break; // matching global
                }
            }
            GlobalhashIndex++;
            if (GlobalhashIndex == MAXVARS)
                GlobalhashIndex = maxlocalvars;
            if (--left == 0)
            { // all the way round: not there
                if (tmp != -1)
                    break; // the blocked slot it passed is free for it
                if (error_on_wrap)
                    ClearVars(0, true);
                error("Too many global variables");
            }
        }
        if (left == 0)
            globalifree = tmp; // not found, and no slot without a name
        else if (VREC(GlobalhashIndex)->name[0] == 0)
        { // not found
            globalifree = GlobalhashIndex;
            if (tmp != -1)
            {
                globalifree = tmp;
                VREC(GlobalhashIndex)->type = T_NOTYPE;
                VREC(GlobalhashIndex)->name[0] = 0;
            }
        }
    }
    *out_hashIndex = GlobalhashIndex;
    *out_ifree = globalifree;
}

// find or create a variable
// the action parameter can be the following (these can be ORed together)
// - V_FIND    a straight forward find, if the variable is not found it is created and set to zero
// - V_NOFIND_ERR    throw an error if not found
// - V_NOFIND_NULL   return a null pointer if not found
// - V_DIM_VAR    dimension an array
// - V_LOCAL   create a local variable
//
// there are four types of variable:
//  - T_NOTYPE a free slot that was used but is now free for reuse
//  - T_STR string variable
//  - T_NBR holds a float
//  - T_INT integer variable
//
// A variable can have a number of characteristics
//  - T_PTR the variable points to another variable's data
//  - T_IMPLIED  the variables type does not have to be specified with a suffix
//  - T_CONST the contents of this variable cannot be changed
//  - T_FUNCT this variable represents the return value from a function
//
// storage of the variable's data:
//      if it is type T_NBR or T_INT the value is held in the variable slot
//      for T_STR a block of memory of MAXSTRLEN size (or size determined by the LENGTH keyword) will be malloc'ed and the pointer stored in the variable slot.
#ifdef rp2350
/* V2b: what findvar does to make a local integer or float for a bound symbol
   at p - a SUB's or FUNCTION's parameter, a FUNCTION's result, a LOCAL - the
   same entry, counts and bindings, in the same order, as the path below makes
   them, without its search.  The RP2350's only: its compiled calls make their
   locals here (2-4% on call-heavy programs), where on the RP2040 the text path
   gained nothing measurable for the RAM it took (Peter, 2026-10-05).  The symbol's newest local (SymL) is all the
   search would look at (with no locals made from text), and a name it has
   checked against the SUBs once (SYMC_NOSUB) stays checked.  NULL, before
   anything has changed, for anything else, which the path below makes with
   its errors: a string, an array, a TYPE, a suffix that clashes, OPTION
   DEFAULT NONE, a name already made at this level (or one left deeper by an
   error), a name's first check against the SUBs, a full local stack. */
static void MIPS16 *__not_in_flash_func(findvar_local)(unsigned char *p, int action)
{
    struct s_vartbl *vr;
    const unsigned char *nv;
    int symk, i, k, n, vtype, suffix = 1;
    skipspace(p);
    if (!issymbol(*p) || !g_LocalIndex || SymTextLocals || (symk = SymCanonAt(p)) < 0)
        return NULL;
#ifdef STRUCTENABLED
    if (g_structcnt > 0 && (SymCold[symk].flags & SYMC_DOT))
        return NULL;
#endif
    if ((!(action & V_FUNCT) && !(SymCold[symk].flags & SYMC_NOSUB)) || (OptionExplicit && !(action & V_DIM_VAR)) ||
        ((i = SymL[symk]) >= 0 && VREC(i)->level >= g_LocalIndex))
        return NULL;
    p = NameView(p, &nv, &n);
    if (*p == '%')
        vtype = T_INT, p++;
    else if (*p == '!')
        vtype = T_NBR, p++;
    else if (*p == '$')
        return NULL;
    else
    {
        suffix = 0;
        vtype = (action & T_IMPLIED) ? (action & (T_NBR | T_INT | T_STR)) : DefaultType;
    }
    if ((suffix && (action & T_IMPLIED) && !(action & vtype)) || (vtype != T_INT && vtype != T_NBR) || *p == '(' ||
        n >= MAXVARLEN || (i = g_localtop) >= LocalLimit || g_Localvarcnt + 1 >= LocalLimit - LocalBase)
        return NULL;
#ifdef STRUCTENABLED
    if (action & T_STRUCT)
        return NULL;
    g_StructMemberType = 0;
    g_StructMemberOffset = 0;
    g_StructMemberSize = 0;
#endif
    emptyarray = 0;
    if (g_slotrec[i] == &g_emptyrec)
        VarLocalChunk(i / VARCHUNK);
    g_Localvarcnt++;
    g_varcnt = g_Globalvarcnt + g_Localvarcnt;
    g_VarIndex = i;
    if (g_option_profiling)
    {
        g_perf_findvar_calls++;
        g_perf_findvar_locals++;
    }
    vr = VREC(i);
    for (k = 0; k < n; k++)
        vr->name[k] = mytoupper(nv[k]);
    if (n < MAXVARLEN)
        vr->name[n] = 0;
    vr->namelen = suffix ? NAMELEN_EXPLICIT : 0;
    vr->type = vtype | (action & (T_IMPLIED | T_CONST));
    g_hashlist[g_hashlistpointer].level = g_LocalIndex;
    g_hashlist[g_hashlistpointer++].hash = i;
    g_localtop = i + 1;
    if (g_localtop > g_localpeak)
        g_localpeak = g_localtop;
    vr->level = g_LocalIndex;
    SymLocalMade(i, symk);
    for (k = 0; k < MAXDIM; k++)
        RAW_DIM((*vr), k) = 0;
    if (vtype & T_NBR)
    {
        vr->val.f = 0;
        return &vr->val.f;
    }
    vr->val.i = 0;
    return &vr->val.i;
}
#endif

#if LOWRAM
/* findvar in two parts on the LOWRAM builds (RP2040 VGA, VGAUSB and WebMite),
   which keep findvar in flash for want of RAM (Peter, 2026-10-02).  A
   reference to an existing variable through a bound symbol - nearly every
   variable a program saved with symbols reads or writes - is answered here,
   in RAM.  Anything else (a name in text, a declaration, a variable to be
   made, a TYPE, a suffix that does not match) goes to
   findvar_slow, in flash, which is findvar as it was.  It is handed over
   before an index is evaluated, so nothing is evaluated twice, and the
   errors are the ones findvar_slow gives. */
static __attribute__((noinline)) void MIPS16 *findvar_slow(unsigned char *p, int action);
void MIPS16 __not_in_flash_func (*findvar)(unsigned char *p, int action)
{
    unsigned char *q = p;
    struct s_vartbl *vr;
    int symk, i, n, vtype = 0, dnbr = 0, deferred = 0;
    int dim[MAXDIM];
    skipspace(q);
    if (!issymbol(*q) || (action & (V_LOCAL | V_DIM_VAR | V_DIM_NEW | V_FUNCT | T_IMPLIED)))
        return findvar_slow(p, action);
    if ((symk = SymCanonAt(q)) < 0)
        return findvar_slow(p, action);
#ifdef STRUCTENABLED
    if (g_structcnt > 0 && (SymCold[symk].flags & SYMC_DOT))
        return findvar_slow(p, action);
#endif
    // its binding: its local at this level, or else its global if no local can hide it
    i = SymL[symk];
    if (i < 0 || VREC(i)->level != g_LocalIndex)
    {
        i = SymG[symk];
        if (i < 0 || (g_LocalIndex && SymTextLocals))
            return findvar_slow(p, action);
    }
    vr = VREC(i);
    q += symbolsize(*q);
    if (*q == '$')
    {
        vtype = T_STR;
        q++;
    }
    else if (*q == '%')
    {
        vtype = T_INT;
        q++;
    }
    else if (*q == '!')
    {
        vtype = T_NBR;
        q++;
    }
    if (vr->name[0] == 0 || !(vr->type & (vtype ? vtype : (DefaultType | T_IMPLIED))))
        return findvar_slow(p, action);
#ifdef STRUCTENABLED
    if (vr->type & T_STRUCT)
        return findvar_slow(p, action);
    g_StructMemberType = 0;
    g_StructMemberOffset = 0;
    g_StructMemberSize = 0;
#endif
    if (g_option_profiling)
    { // (counted as findvar_slow counts them, so that profiling does not change the path)
        g_perf_findvar_calls++;
        if (i < maxlocalvars)
            g_perf_findvar_locals++;
        else
            g_perf_findvar_globals++;
    }
    emptyarray = 0;
    if (*q == '(')
    {
        unsigned char *pp = q + 1;
        skipspace(pp);
        if ((action & V_EMPTY_OK) && *pp == ')')
        { // an empty array, eg  ()
            emptyarray = 1;
            dnbr = -1;
        }
        else
        { // the indices, as findvar_slow reads them
            getargs(&q, MAXDIM * 2, (unsigned char *)"(,");
            if ((argc & 0x01) == 0)
                error("Dimensions");
            dnbr = argc / 2 + 1;
            if (dnbr > MAXDIM)
                error("Dimensions");
            memset(dim, 0, sizeof(dim));
            for (n = 0; n < argc; n += 2)
            {
                MMFLOAT f;
                long long int in;
                char *sv;
                int targ = T_NOTYPE;
                evaluate(argv[n], &f, &in, (unsigned char **)&sv, &targ, false);
                if (targ == T_STR)
                    dnbr = MAXDIM; // (an error below, with the right message)
                if (targ == T_NBR)
                    in = FloatToInt32(f);
                else if (targ == T_INT && in != (int)in)
                    error("Index out of bounds");
                dim[n / 2] = in;
                if (dim[n / 2] < g_OptionBase)
                {
                    if (action & V_NOFIND_NULL)
                        deferred = 1;
                    else
                        error("Dimensions");
                }
            }
            emptyarray = 0; // (an index can look up a whole array, a(BOUND(b())), or a structure's member, a(p.x))
#ifdef STRUCTENABLED
            g_StructMemberType = 0;
#endif
        }
    }
    g_VarIndex = i;
    if (dnbr == 0)
    {
        if (DimIsAllocated(RAW_DIM((*vr), 0)))
            error("Array dimensions");
    }
    else if (dnbr == -1)
    {
        if (DimIsScalar(RAW_DIM((*vr), 0)))
            error("Array dimensions");
    }
    else
    {
        for (n = 0; n < MAXDIM && !DimIsEnd(RAW_DIM((*vr), n)); n++)
            ;
        if (n != dnbr)
            error("Array dimensions");
    }
    if (dnbr == -1 || DimIsScalar(RAW_DIM((*vr), 0)))
    {
        if (dnbr == -1 || vr->type & (T_PTR | T_STR))
            return vr->val.s;
        if (vr->type & T_INT)
            return &(vr->val.i);
        return &(vr->val.f);
    }
    if (deferred)
        error("Dimensions");
    for (n = 0; n < dnbr; n++)
        if (dim[n] > DimUpper(RAW_DIM((*vr), n)) || dim[n] < g_OptionBase)
            error("Index out of bounds");
    int nbr = dim[0] - g_OptionBase, m = 1;
    for (n = 1; n < dnbr; n++)
    {
        m *= DimElements(RAW_DIM((*vr), n - 1));
        nbr += (dim[n] - g_OptionBase) * m;
    }
    if (vr->type & T_NBR)
        return vr->val.s + (nbr * sizeof(MMFLOAT));
    if (vr->type & T_INT)
        return vr->val.s + (nbr * sizeof(long long int));
    return vr->val.s + (nbr * (vr->size + 1));
}

static __attribute__((noinline)) void MIPS16 *findvar_slow(unsigned char *p, int action)
{
#else
/***********************************************************************************************
 * FUNCTION: findvar() - Find or create a variable
 *
 * Changes from original:
 * - MAXVARS/2 replaced with maxlocalvars for local variable range
 * - MAXVARS/2 replaced with maxglobalvars for global variable range
 * - hash % (MAXVARS/2) replaced with hash % maxlocalvars
 * - Global offset is now maxlocalvars instead of MAXVARS/2
 ***********************************************************************************************/
#if defined(rp2350) || defined(PICOMITEMIN)
void MIPS32 __not_in_flash_func (*findvar)(unsigned char *p, int action)
#else
void MIPS16 __not_in_flash_func (*findvar)(unsigned char *p, int action)
#endif
{
#endif
    unsigned char name[MAXVARLEN + 1];
    int i = 0, j, size, ifree = -1, globalifree, localifree, nbr, dnbr = 0, vtype = 0, vindex, namelen = 0, tmp;
    unsigned char *s = name, *x, u, suffix = 0;
    void *mptr;
    int GlobalhashIndex = 0, OriginalGlobalHash = 0; // (set from the hash before any search)
    int LocalhashIndex;
    uint32_t hash = FNV_offset_basis;
    int dim[MAXDIM];
    int dim_error_deferred = 0; // set if V_NOFIND_NULL deferred a "Dimensions" error
    int symk = -1;              // the name's canonical entry, if it is a bound symbol (see Symbols.h)
    unsigned char *symp = NULL; // that symbol, while its name is still unread
#ifdef rp2350
    if ((action & V_LOCAL) && (mptr = findvar_local(p, action)) != NULL)
        return mptr; // a local made for a bound symbol (V2b)
#endif
#ifdef STRUCTENABLED
    g_StructMemberType = 0;   // Reset struct member type flag
    g_StructMemberOffset = 0; // Reset struct member offset
    g_StructMemberSize = 0;   // Reset struct member size
#endif
    emptyarray = 0;
    if (g_option_profiling)
        g_perf_findvar_calls++;

    globalifree = -1;
    tmp = -1;
    // what the name's hash gives the search below
#define FINDVAR_HASHES()                                         \
    do                                                           \
    {                                                            \
        GlobalhashIndex = (hash % maxglobalvars) + maxlocalvars; \
        OriginalGlobalHash = GlobalhashIndex - 1;                \
        if (OriginalGlobalHash < maxlocalvars)                   \
            OriginalGlobalHash += maxglobalvars;                 \
        if (namelen != MAXVARLEN)                                \
            *s = 0;                                              \
    } while (0)
    // read a symbol's name into name[] as the text path would
#define FINDVAR_SYMNAME(sp)                  \
    do                                       \
    {                                        \
        const unsigned char *nv;             \
        int nl;                              \
        NameView(sp, &nv, &nl);              \
        if (nl >= MAXVARLEN)                 \
            error("Variable name too long"); \
        while (nl--)                         \
        {                                    \
            u = mytoupper(*nv++);            \
            hash ^= u;                       \
            hash *= FNV_prime;               \
            *s++ = u;                        \
            namelen++;                       \
        }                                    \
    } while (0)
#ifdef STRUCTENABLED
#define FINDVAR_DOTBLOCKS(k) (g_structcnt > 0 && (SymCold[k].flags & SYMC_DOT))
#else
#define FINDVAR_DOTBLOCKS(c) 0
#endif

    // check the first char for a legal variable name
    skipspace(p);
    if (issymbol(*p) && (symk = SymCanonAt(p)) >= 0 && !FINDVAR_DOTBLOCKS(symk))
    {
        // a symbol with bindings (see Symbols.h): its name is read only if
        // the binding below cannot be used
        symp = p;
        p += symbolsize(*p);
    }
    else
    {
        symk = -1;
        if (issymbol(*p))
        {
            FINDVAR_SYMNAME(p);
            p += symbolsize(*p);
        }
        else
        {
            if (!isnamestart(*p))
                error("Variable name");
            do
            {
                u = mytoupper(*p++);
                hash ^= u;
                hash *= FNV_prime;
                *s++ = u;
                if (++namelen > MAXVARLEN)
                    error("Variable name too long");
            } while (isnamechar(*p));
            // a name is at most MAXVARLEN-1 (31) characters, as the manual says, so it
            // always ends in a zero in the entry; only STATIC's hidden global, the
            // SUB's name, 0x1E and the variable's (the two up to 31 together), is 32
            if (namelen == MAXVARLEN && memchr(name, 0x1e, MAXVARLEN) == NULL)
                error("Variable name too long");
        }
        FINDVAR_HASHES();
    }

    // check the terminating char and set the type
    if (*p == '$')
    {
        if ((action & T_IMPLIED) && !(action & T_STR))
            error("Conflicting variable type");
        vtype = T_STR;
        suffix = 1;
        p++;
    }
    else if (*p == '%')
    {
        if ((action & T_IMPLIED) && !(action & T_INT))
            error("Conflicting variable type");
        vtype = T_INT;
        suffix = 1;
        p++;
    }
    else if (*p == '!')
    {
        if ((action & T_IMPLIED) && !(action & T_NBR))
            error("Conflicting variable type");
        vtype = T_NBR;
        suffix = 1;
        p++;
    }
    else if ((action & V_DIM_VAR) && DefaultType == T_NOTYPE && !(action & T_IMPLIED))
        error("Variable type not specified");
    else
        vtype = 0;

#ifdef STRUCTENABLED
    // Check for struct member access (variable.member or variable.nested.member).
    // Skip entirely when no STRUCT types are defined in the program - in that
    // case a dot in a name is just part of a normal MMBasic variable name, and
    // FindStructBase would do a full second hash+probe of the var table only to
    // return -1. Guarding on g_structcnt eliminates the double lookup for every
    // dotted variable name in programs that don't use STRUCT.
    if (g_structcnt > 0 && symp == NULL) // (a bound symbol has no '.' in its name)
    {
        unsigned char *dot = (unsigned char *)strchr((char *)name, '.');
        if (dot != NULL)
        {
            // Split name into base and member
            int baselen = dot - name;
            unsigned char basename[MAXVARLEN + 1];
            unsigned char membername[MAXVARLEN + 1];
            memcpy(basename, name, baselen);
            basename[baselen] = 0;

            // Copy member path
            unsigned char *src = dot + 1;
            int mlen = 0;
            while (src[mlen] && mlen < MAXVARLEN)
            {
                membername[mlen] = src[mlen];
                mlen++;
            }
            membername[mlen] = 0;

            // Find the base struct variable using helper (NOT in RAM)
            int member_type;
            int struct_idx = FindStructBase(basename, baselen, &vindex);

            if (struct_idx >= 0)
            {
                // Found a valid struct - resolve the member path using helper (NOT in RAM)
                void *result = ResolveStructMember(
                    VREC(vindex)->val.s, // struct data pointer
                    struct_idx,          // struct type index
                    membername,          // member path
                    &p,                  // parse position (updated)
                    &member_type         // OUTPUT: member type
                );

                g_VarIndex = vindex;
                emptyarray = 0; // (its index may have set it)
                // struct base is always in the global half of the var table
                if (g_option_profiling)
                {
                    if (vindex < maxlocalvars)
                        g_perf_findvar_locals++;
                    else
                        g_perf_findvar_globals++;
                }
                g_StructMemberType = member_type;
                return result;
            }
            // Not a struct - fall through to normal processing
        }
    }
#endif

    // check if this is an array
    if (*p == '(')
    {
        char *pp = (char *)p + 1;
        skipspace(pp);
        if (action & V_EMPTY_OK && *pp == ')')
        { // if this is an empty array.  eg  ()
            emptyarray = 1;
            dnbr = -1; // flag this
        }
        else
        { // else, get the dimensions
            // start a new block - getargs macro must be the first executable stmt in a block
            // split the argument into individual elements
            // find the value of each dimension and store in dims[]
            // the bracket in "(," is a signal to getargs that the list is in brackets
            getargs(&p, MAXDIM * 2, (unsigned char *)"(,");
            if ((argc & 0x01) == 0)
                error("Dimensions");
            dnbr = argc / 2 + 1;
            if (dnbr > MAXDIM)
                error("Dimensions");
            memset(dim, 0, sizeof(dim));
            for (i = 0; i < argc; i += 2)
            {
                MMFLOAT f;
                long long int in;
                char *s;
                int targ = T_NOTYPE;
                evaluate(argv[i], &f, &in, (unsigned char **)&s, &targ, false); // get the value and type of the argument
                if (targ == T_STR)
                {
                    if (action & V_DIM_VAR)
                        error("Dimensions"); // (DIM a("x") made an array of whatever size was left in the integer)
                    dnbr = MAXDIM; // force an error to be thrown later (with the correct message)
                }
                if (targ == T_NBR)
                    in = FloatToInt32(f);
                else if (targ == T_INT && in != (int)in)
                    error("Index out of bounds"); // too big for any array: must not wrap to a small index
                dim[i / 2] = in;
                if (dim[i / 2] < g_OptionBase)
                {
                    // If caller will accept "not found", defer the error until
                    // we know the variable actually exists.  This avoids false
                    // "Dimensions" errors when a user-defined function like
                    // SX(-24) is mistakenly parsed as an array reference.
                    if (action & V_NOFIND_NULL)
                        dim_error_deferred = 1;
                    else
                        error("Dimensions");
                }
            }

            // After getargs, advance p past the (indices) - makeargs doesn't update *p
            // This is needed for struct array member access like points(4).x
            if (*p == '(')
            {
                unsigned char *ptemp = p + 1;
                int depth = 1;
                while (depth > 0 && *ptemp)
                {
                    if (*ptemp == '"')
                    { // a string's brackets do not count (issue #104)
                        while (ptemp[1] && ptemp[1] != '"')
                            ptemp++;
                        if (ptemp[1])
                            ptemp++;
                    }
                    else if (*ptemp == '(' || (tokentype(*ptemp) & T_FUN))
                        depth++;
                    else if (*ptemp == ')')
                        depth--;
                    ptemp++;
                }
                p = ptemp; // Now points past the closing )
            }
            emptyarray = 0; // (an index can look up a whole array: a(BOUND(b())))
        }
#ifdef STRUCTENABLED
        // An index may have been a structure's member (a(p.x)): its nested findvar
        // left the member state set. Clear it; the struct paths below set it again.
        g_StructMemberType = 0;
        g_StructMemberOffset = 0;
        g_StructMemberSize = 0;
#endif
    }

    // we now have the variable name and, if it is an array, the parameters
    if (symp != NULL)
    {
        // a bound symbol (see Symbols.h), unless this is a declaration: its
        // local at this level, or else its global if no local can hide it
        if (!(action & (V_LOCAL | V_DIM_VAR | V_DIM_NEW | V_FUNCT)))
        {
            i = SymL[symk];
            if (i >= 0 && VREC(i)->level == g_LocalIndex)
            {
                ifree = -1;
                goto findvar_found;
            }
            i = SymG[symk];
            if (i >= 0 && (!g_LocalIndex || !SymTextLocals))
            {
                ifree = -1;
                goto findvar_found;
            }
        }
        FINDVAR_SYMNAME(symp); // otherwise search for it by name as always
        FINDVAR_HASHES();
        symp = NULL;
    }

    // search the table looking for a match

    if (g_LocalIndex)
    {
        // Search this level's locals first: the top of the local stack (P6 F2).
        // A symbol's newest local answers it (F3) if that is at this level or
        // below it; the walk when a local made from text lives (it has no
        // binding) or the newest is deeper (one left by an error).
        LocalhashIndex = -1;
        if (symk >= 0 && !SymTextLocals && ((j = SymL[symk]) < 0 || VREC(j)->level <= g_LocalIndex))
        {
            if (j >= 0 && VREC(j)->level == g_LocalIndex)
                LocalhashIndex = j;
        }
        else
            LocalhashIndex = find_local_slot(name, namelen);
        if (LocalhashIndex >= 0)
            localifree = -1;
        else
        {
            // Not a local here; fall through to the global table, unless a
            // local is being made, which has no use for it (F3)
            localifree = g_localtop; // where a new local would go
            if (!(action & V_LOCAL))
                probe_global_slot(name, namelen,
                                  GlobalhashIndex, OriginalGlobalHash,
                                  1, // error on wrap (preserves historical behaviour)
                                  &GlobalhashIndex, &globalifree);
        }
    }
    else
    {
        localifree = 9999; // set a marker that a local variable is irrelevant
        probe_global_slot(name, namelen,
                          GlobalhashIndex, OriginalGlobalHash,
                          0, // do not raise on wrap (preserves historical behaviour)
                          &GlobalhashIndex, &globalifree);
    }

    // At this point we know if a local variable has been found or if a global variable has been found
    if (action & V_LOCAL)
    {
        // if we declared the variable as LOCAL within a sub/fun and an existing local was found
        if (localifree == -1)
            error((action & V_DIM_NEW) ? "$ already declared"
                                       : "$ Local variable already declared",
                  name);
    }
    else if (action & V_DIM_VAR)
    {
        // if are using DIM to declare a global variable and an existing global variable was found
        if (globalifree == -1)
            error((action & V_DIM_NEW) ? "$ already declared"
                                       : "$ Global variable already declared",
                  name);
    }
    // we are not declaring the variable but it may need to be created
    if (action & V_LOCAL)
    {
        if (localifree >= LocalLimit)
        { // the local stack is full (P6 F2), as the hash probe's wrap-round was
            ClearVars(0, true);
            error("Too many local variables");
        }
        ifree = i = localifree;
    }
    else if (localifree == -1)
    { // can only happen when a local variable has been found so we can ignore everything global
        ifree = -1;
        i = LocalhashIndex;
    }
    else if (globalifree == -1)
    { // A global variable has been found
        ifree = -1;
        i = GlobalhashIndex;
    }
    else
    { // nothing has been found so we are going to create a global unless EXPLICIT is set
        ifree = i = globalifree;
    }

    // if we found an existing and matching variable
    // set the global g_VarIndex indicating the index in the table
findvar_found:
    if (ifree == -1 && VREC(i)->name[0] != 0)
    {
        g_VarIndex = vindex = i;
        struct s_vartbl *vr = VREC(i); // its record, read once
        if (symk >= 0 && vindex >= maxlocalvars)
            SymG[symk] = vindex; // bind the symbol to this global (see Symbols.h)
        if (g_option_profiling)
        {
            if (vindex < maxlocalvars)
                g_perf_findvar_locals++;
            else
                g_perf_findvar_globals++;
        }

        // check that the dimensions match.  Fast paths for the common
        // cases (scalar reference, empty-array reference) avoid the
        // MAXDIM-iteration counting loop that fired on every resolved
        // findvar() call.  Only true array references (dnbr > 0) still
        // need to count and compare dimensions.
        if (dnbr == 0)
        {
            // scalar reference: declared variable must also be scalar
            if (DimIsAllocated(RAW_DIM((*vr), 0)))
                error("Array dimensions");
            i = 0;
        }
        else if (dnbr == -1)
        {
            // empty-array reference (e.g. arr()): variable must be an array
            if (DimIsScalar(RAW_DIM((*vr), 0)))
                error("Array dimensions");
        }
        else
        {
            // array reference with explicit indices: count declared dims
            for (i = 0; i < MAXDIM && !DimIsEnd(RAW_DIM((*vr), i)); i++)
                ;
            if (i != dnbr)
                error("Array dimensions");
        }

        if (!(vr->type & (vtype ? vtype : (DefaultType | T_IMPLIED))))
            FindvarTypeError(symp, name); // (the fast path may not have read the name)

        // if it is a non arrayed variable or an empty array it is easy, just calculate and return a pointer to the value
        if (dnbr == -1 || DimIsScalar(RAW_DIM((*vr), 0)))
        {
#ifdef STRUCTENABLED
            // For empty array struct access like sortArr().x, skip past () first
            if (dnbr == -1 && (vr->type & T_STRUCT) && *p == '(')
            {
                p++; // skip (
                skipspace(p);
                if (*p == ')')
                    p++; // skip )
                skipspace(p);
            }
            // Check for struct member access on simple (non-array) struct: pt.x or sortArr().x
            if ((vr->type & T_STRUCT) && *p == '.')
            {
                unsigned char *struct_ptr = vr->val.s;
                int struct_idx = (int)vr->size;

                p++; // skip the dot

                // Parse member name into buffer
                unsigned char membername[MAXVARLEN + 1];
                int mn = 0;
                p = CopyName(p, membername, &mn);
                if (*p == '$' || *p == '%' || *p == '!')
                    p++;

                // Use unified helper (NOT in RAM)
                int member_type;
                void *result = ResolveStructMember(struct_ptr, struct_idx, membername, &p, &member_type);
                g_VarIndex = vindex; // (the member's index, s.v(i), was looked up since: the caller took i's type for the member's)
                emptyarray = (dnbr == -1);
                g_StructMemberType = member_type;
                return result;
            }
            // For whole struct access (no member), return pointer to struct data
            if (vr->type & T_STRUCT)
            {
                return vr->val.s;
            }
#endif
            if (dnbr == -1 || vr->type & (T_PTR | T_STR))
            {
                void *r = vr->val.s; // if it is a string or pointer just return the pointer to the data
                return r;
            }
            else if (vr->type & (T_INT))
            {
                void *r = &(vr->val.i); // must be an integer, point to its value
                return r;
            }
            else
            {
                void *r = &(vr->val.f); // must be a straight number (float), point to its value
                return r;
            }
        }

        // if we reached this point it must be a reference to an existing array
        // check that we are not using DIM and that all parameters are within the dimensions
        if (dim_error_deferred)
            error("Dimensions");
        if (action & V_DIM_VAR)
            error("Cannot re dimension array");
        for (i = 0; i < dnbr; i++)
        {
            if (dim[i] > DimUpper(RAW_DIM((*vr), i)) || dim[i] < g_OptionBase)
                error("Index out of bounds");
        }

        // then calculate the index into the array.  Bug fix by Gerard Sexton.
        nbr = dim[0] - g_OptionBase;
        j = 1;
        for (i = 1; i < dnbr; i++)
        {
            j *= DimElements(RAW_DIM((*vr), i - 1));
            nbr += (dim[i] - g_OptionBase) * j;
        }

#ifdef STRUCTENABLED
        // Check for struct member access after array index: points(0).x or points(0).nested.member
        if (vr->type & T_STRUCT)
        {
            int current_struct_idx = (int)vr->size;
            if (current_struct_idx < 0 || current_struct_idx >= g_structcnt)
                error("Invalid structure type index");
            int struct_size = g_structtbl[current_struct_idx]->total_size;
            unsigned char *struct_ptr = vr->val.s + (nbr * struct_size);

            skipspace(p);
            if (*p == '.')
            {
                p++; // skip the dot

                // Parse member name into buffer
                unsigned char membername[MAXVARLEN + 1];
                int mn = 0;
                p = CopyName(p, membername, &mn);
                if (*p == '$' || *p == '%' || *p == '!')
                    p++;

                // Use unified helper (NOT in RAM)
                int member_type;
                void *result = ResolveStructMember(struct_ptr, current_struct_idx, membername, &p, &member_type);
                g_VarIndex = vindex; // (as above: s(0).v(i))
                emptyarray = 0;
                g_StructMemberType = member_type;
                return result;
            }
            // No member access - return whole struct element
            g_StructMemberType = 0;
            return struct_ptr;
        }
#endif

        // finally return a pointer to the value
        if (vr->type & T_NBR)
            return vr->val.s + (nbr * sizeof(MMFLOAT));
        else if (vr->type & T_INT)
            return vr->val.s + (nbr * sizeof(long long int));
        else
            return vr->val.s + (nbr * (vr->size + 1));
    }

    // we reached this point if no existing variable has been found
    if (action & V_NOFIND_ERR)
        error("Cannot find $", name);
    if (action & V_NOFIND_NULL)
        return NULL;
#ifdef PICOMITEWEB
    if (((OptionExplicit && !OffHere(&ExplicitOff)) || dnbr != 0) && !(action & V_DIM_VAR))
#else
    if ((OptionExplicit || dnbr != 0) && !(action & V_DIM_VAR))
#endif
        error("$ is not declared", name);
    if (vtype == 0)
    {
        if (action & T_IMPLIED)
#ifdef STRUCTENABLED
            vtype = (action & (T_NBR | T_INT | T_STR | T_STRUCT));
#else
            vtype = (action & (T_NBR | T_INT | T_STR));
#endif
        else
            vtype = DefaultType;
    }
    // now scan the sub/fun table to make sure that there is not a sub/fun with the same name
    // (once it has passed for a symbol's name it holds for the run: P6 F3)
    if (symk >= 0 && (SymCold[symk].flags & SYMC_NOSUB))
        ;
    else if (!(action & V_FUNCT))
    { // don't do this if we are defining the local variable for a function name
        if (NameFind(name, namelen, hash, (1 << NK_SUB) | (1 << NK_FUN)) != NULL)
            error("A sub/fun has the same name: $", name);
        if (symk >= 0)
            SymCold[symk].flags |= SYMC_NOSUB;
    }
    // set a default string size
    size = MAXSTRLEN;

    // if it is an array we must be dimensioning it
    // if it is a string array we skip over the dimension values and look for the LENGTH keyword
    // and if found find the string size and change the g_vartbl entry
    if (action & V_DIM_VAR)
    {
        if (vtype & T_STR)
        {
            i = 0;
            if (*p == '(')
            {
                do
                {
                    if (*p == '"')
                    { // a string's brackets do not count (issue #104)
                        while (p[1] && p[1] != '"')
                            p++;
                        if (p[1])
                            p++;
                    }
                    else if (*p == '(' || (tokentype(*p) & T_FUN))
                        i++;
                    else if (*p == ')')
                        i--;
                    p++;
                } while (i && *p);
            }
            skipspace(p);
            if ((s = checkstring(p, (unsigned char *)"LENGTH")) != NULL)
                size = getint(s, 1, MAXSTRLEN);
            else if (!(*p == ',' || *p == 0 || tokenfunction(*p) == op_equal || tokenfunction(*p) == op_invalid))
                error("Unexpected text: $", p);
        }
    }

    // at this point we need to create the variable
    // as a result of the previous search ifree is the index to the entry that we should use

    // The counts must match the variables that exist.  So the limits are tested
    // before anything is counted, and everything that can fail is done before
    // the entry is written: a local is counted as it is pushed (ClearVars drops
    // every pushed one), a global once it is complete (VarCounted).
    if (ifree >= maxlocalvars) // CHANGED: was MAXVARS/2
    {
        if (g_Globalvarcnt + 1 >= maxglobalvars) // CHANGED: was MAXVARS/2
            error("Not enough Global variable memory");
    }
    else
    {
        if (g_Localvarcnt + 1 >= LocalLimit - LocalBase) // CHANGED: was MAXVARS/2
            error("Not enough Local variable memory");
    }
    for (i = 0; i < dnbr; i++)
#if DIM_DECODE_ENABLED
        // an upper bound equal to OPTION BASE is a single element dimension
        if (dim[i] < g_OptionBase)
#else
        if (dim[i] <= g_OptionBase)
#endif
            error("Dimensions");
    if (ifree >= maxlocalvars)
        VarRecordTake(ifree); // a global's record (see MMBasic.h)
    else if (g_slotrec[ifree] == &g_emptyrec)
        VarLocalChunk(ifree / VARCHUNK); // the local stack's first time this high
#ifdef STRUCTENABLED
    unsigned char *structmem = NULL;
    if ((vtype & T_STRUCT) && dnbr != -1)
    {
        if (g_StructArg < 0 || g_StructArg >= g_structcnt)
            error("Invalid structure type");
        if (dnbr == 0)
            structmem = GetMemory(g_structtbl[g_StructArg]->total_size); // a simple structure's data
    }
#endif
    if (ifree < maxlocalvars)
    {
        g_Localvarcnt++;
        g_varcnt = g_Globalvarcnt + g_Localvarcnt;
    }
    g_VarIndex = vindex = ifree;
    if (g_option_profiling)
    {
        if (vindex < maxlocalvars)
            g_perf_findvar_locals++;
        else
            g_perf_findvar_globals++;
    }

    // initialise it: save the name, set the initial value to zero and set the type
    s = name;
    x = VREC(ifree)->name;
    j = namelen;
    while (j--)
        *x++ = *s++;
    if (namelen < MAXVARLEN)
        *x++ = 0;
    VREC(ifree)->namelen = 0; // Initialize flags field (no longer stores length)
    VREC(ifree)->type = vtype | (action & (T_IMPLIED | T_CONST));
    if (suffix)
        VREC(ifree)->namelen |= NAMELEN_EXPLICIT;
    if (ifree < maxlocalvars) // CHANGED: was MAXVARS/2
    {
        g_hashlist[g_hashlistpointer].level = g_LocalIndex;
        g_hashlist[g_hashlistpointer++].hash = ifree;
        g_localtop = ifree + 1; // (the stack's next slot, P6 F2)
        if (g_localtop > g_localpeak)
            g_localpeak = g_localtop;
        VREC(ifree)->level = g_LocalIndex;
        SymLocalMade(ifree, symk); // the name's newest local (see Symbols.h)
    }
    else
    {
        VREC(ifree)->level = 0;
        if (symk >= 0)
            SymG[symk] = ifree; // bound as it is made, as the next lookup would bind it: a compiled
                                // statement that meets it before any lookup then need not run as text
    }
    for (j = 0; j < MAXDIM; j++)
        RAW_DIM((*VREC(ifree)), j) = 0;

    // the easy request is for is a non array numeric variable, so just initialise to
    // zero and return the pointer
    if (dnbr == 0)
    {
        if (vtype & T_NBR)
        {
            VREC(ifree)->val.f = 0;
            VarCounted(ifree);
            return &(VREC(ifree)->val.f);
        }
        else if (vtype & T_INT)
        {
            VREC(ifree)->val.i = 0;
            VarCounted(ifree);
            return &(VREC(ifree)->val.i);
        }
#ifdef STRUCTENABLED
        else if (vtype & T_STRUCT)
        {
            // Simple (non-array) structure variable: its type was checked and its
            // data allocated before the entry was written (structmem)
            VREC(ifree)->size = g_StructArg; // Store struct index in size field
            VREC(ifree)->val.s = structmem;
            VarCounted(ifree);
            return VREC(ifree)->val.s;
        }
#endif
    }

    // if this is a definition of an empty array (only used in the parameter list for a sub/function)
    if (dnbr == -1)
    {
        RAW_DIM((*VREC(vindex)), 0) = -1; // let the caller know that this is an empty array and needs more work
#ifdef STRUCTENABLED
        // For struct array parameters, store the struct type index from g_StructArg
        if ((vtype & T_STRUCT) && g_StructArg >= 0 && g_StructArg < g_structcnt)
        {
            VREC(vindex)->size = g_StructArg;
        }
#endif
        VarCounted(ifree);
        return VREC(vindex)->val.s; // just return a pointer to the data element as it will be replaced in the sub/fun with a pointer
    }

    // if this is an array copy the array dimensions and calculate the overall size
    // for a non array string this will leave nbr = 1 which is just what we want
    for (nbr = 1, i = 0; i < dnbr; i++)
    { // (the bounds were checked before the entry was written)
        RAW_DIM((*VREC(vindex)), i) = DimEncode(dim[i]);
        nbr *= (dim[i] + 1 - g_OptionBase);
    }

    // we now have a string, an array of strings or an array of numbers
    // all need some memory to be allocated (note: GetMemory() zeros the memory)

    // First, set the important characteristics of the variable to indicate that the
    // variable is not allocated.  Thus, if GetMemory() fails with "not enough memory",
    // the variable will remain not allocated: a blocked slot, '~' like one ERASE
    // leaves, so a lookup still walks past it to a variable that probed through it
    // (a name of 0 would end the walk there and that variable would be made twice).
    // A global is not counted until it is complete, so a failure leaves the count right.
    VREC(ifree)->val.s = NULL;
    VREC(ifree)->type = T_BLOCKED;
    i = *VREC(ifree)->name;
    *VREC(ifree)->name = '~';
    j = RAW_DIM((*VREC(ifree)), 0);
    RAW_DIM((*VREC(ifree)), 0) = 0;

    // Now, grab the memory
    if (vtype & (T_NBR | T_INT))
    {
        tmp = (nbr * sizeof(MMFLOAT));
        if (tmp <= 256)
            mptr = GetMemory(STRINGSIZE);
        else
            mptr = GetMemory(tmp);
    }
#ifdef STRUCTENABLED
    else if (vtype & T_STRUCT)
    {
        // Structure array
        if (g_StructArg < 0 || g_StructArg >= g_structcnt)
            error("Invalid structure type");
        int structsize = g_structtbl[g_StructArg]->total_size;
        tmp = nbr * structsize;
        mptr = GetMemory(tmp);
        size = g_StructArg; // Store struct index in size field
    }
#endif
    else
    {
        tmp = (nbr * (size + 1));
        if (tmp <= (MAXDIM - 1) * sizeof(RAW_DIM((*VREC(ifree)), 1)) && j == 0)
            mptr = (void *)&RAW_DIM((*VREC(ifree)), 1);
        else if (tmp <= 256)
            mptr = GetMemory(STRINGSIZE);
        else
            mptr = GetMemory(tmp);
    }

    // If we reached here the memory request was successful, so restore the details of
    // the variable that were saved previously and set the variables pointer to the
    // allocated memory
    VREC(ifree)->type = vtype | (action & (T_IMPLIED | T_CONST));
    if (suffix)
        VREC(ifree)->namelen |= NAMELEN_EXPLICIT;
    *VREC(ifree)->name = i;
    RAW_DIM((*VREC(ifree)), 0) = j;
    VREC(ifree)->size = size;
    VREC(ifree)->val.s = mptr;
    VarCounted(ifree);
    return mptr;
}

#ifdef rp2350
void __not_in_flash_func(MakeCommaSeparatedArgs)(unsigned char **p, int maxargs, unsigned char *argbuf, unsigned char *argv[], int *argc)
{
    unsigned char *op;
    int inarg;
    unsigned char *tp;

    TestStackOverflow(); // throw an error if we have overflowed the PIC32's stack

    tp = *p;
    op = argbuf;
    *argc = 0;
    inarg = false;

    // skip leading spaces
    while (*tp == ' ')
        tp++;

    // the main processing loop
    while (*tp)
    {
        // comment char causes the rest of the line to be skipped
        if (*tp == '\'')
        {
            break;
        }

        // check for comma delimiter
        if (*tp == ',')
        {
            if (inarg)
            { // if we have been processing an argument
                while (op > argbuf && *(op - 1) == ' ')
                    op--;  // trim trailing spaces
                *op++ = 0; // terminate it
            }
            else if (*argc)
            {                         // otherwise we have two delimiters in a row (except for the first argument)
                argv[(*argc)++] = op; // create a null argument to go between the two delimiters
                *op++ = 0;            // and terminate it
            }

            inarg = false;
            if (*argc >= maxargs)
                SyntaxError();
            ;
            argv[(*argc)++] = op; // save the pointer for this delimiter
            *op++ = *tp++;        // copy the comma
            *op++ = 0;            // terminate it
            continue;
        }

        // remove all spaces (outside of quoted text and bracketed text)
        if (!inarg && *tp == ' ')
        {
            tp++;
            continue;
        }

        // not a special char so we must start a new argument
        if (!inarg)
        {
            if (*argc >= maxargs)
                SyntaxError();
            ;
            argv[(*argc)++] = op; // save the pointer for this arg
            inarg = true;
        }

        // if an opening bracket '(' copy everything until we hit the matching closing bracket
        // this includes special characters such as , and keeps track of any nested brackets
        if (*tp == '(' || (tokentype(*tp) & T_FUN))
        {
            int x;
            x = (getclosebracket(tp) - tp) + 1;
            memcpy(op, tp, x);
            op += x;
            tp += x;
            continue;
        }

        // if quote mark (") copy everything until the closing quote
        // this includes special characters such as ,
        // the tokenise() function will have ensured that the closing quote is always there
        if (*tp == '"')
        {
            do
            {
                *op++ = *tp++;
                if (*tp == 0)
                    SyntaxError();
                ;
            } while (*tp != '"');
            *op++ = *tp++;
            continue;
        }

        // anything else is just copied into the argument
        *op++ = *tp++;
    }
    while (op - 1 > argbuf && *(op - 1) == ' ')
        --op; // trim any trailing spaces on the last argument
    *op = 0;  // terminate the last argument
    if (*argc < maxargs) // after a trailing delimiter, argc > k && *argv[k + 1] reads this entry: "", not stack
        argv[*argc] = op;
}
#endif
/********************************************************************************************************************************************
 utility routines
 these routines form a library of functions that any command or function can use when dealing with its arguments
 by centralising these routines it is hoped that bugs can be more easily found and corrected (unlike bwBasic !)
*********************************************************************************************************************************************/

// take a line of basic code and split it into arguments
// this function should always be called via the macro getargs
//
// a new argument is created by any of the chars in the string delim (not in brackets or quotes)
// with this function commands have much less work to do to evaluate the arguments
//
// The arguments are:
//   pointer to a pointer which points to the string to be broken into arguments.
//   the maximum number of arguments that are expected.  an error will be thrown if more than this are found.
//   buffer where the returned strings are to be stored
//   pointer to an array of strings that will contain (after the function has returned) the values of each argument
//   pointer to an integer that will contain (after the function has returned) the number of arguments found
//   pointer to a string that contains the characters to be used in spliting up the line.  If the first unsigned char of that
//       string is an opening bracket '(' this function will expect the arg list to be enclosed in brackets.
void MIPS16 __not_in_flash_func(makeargs)(unsigned char **p, int maxargs, unsigned char *argbuf, unsigned char *argv[], int *argc, unsigned char *delim)
{
    unsigned char *op;
    int inarg, expect_cmd, expect_bracket, then_tkn, else_tkn;
    unsigned char *tp;

    TestStackOverflow(); // throw an error if we have overflowed the PIC32's stack

    tp = *p;
    op = argbuf;
    *argc = 0;
    inarg = false;
    expect_cmd = false;
    expect_bracket = false;
    then_tkn = tokenTHEN;
    else_tkn = tokenELSE;

    // skip leading spaces
    while (*tp == ' ')
        tp++;

    // check if we are processing a list enclosed in brackets and if so
    //  - skip the opening bracket
    //  - flag that a closing bracket should be found
    if (*delim == '(')
    {
        if (*tp != '(')
            SyntaxError();
        ;
        expect_bracket = true;
        delim++;
        tp++;
    }

    // the main processing loop
    while (*tp)
    {

        if (expect_bracket == true && *tp == ')')
            break;

        // comment char causes the rest of the line to be skipped
        if (*tp == '\'')
        {
            break;
        }

        // the special characters that cause the line to be split up are in the string delim
        // any other chars form part of the one argument
        if (strchr((char *)delim, (char)*tp) != NULL && !expect_cmd)
        {
            if (*tp == then_tkn || *tp == else_tkn)
                expect_cmd = true;
            if (inarg)
            { // if we have been processing an argument
                while (op > argbuf && *(op - 1) == ' ')
                    op--;  // trim trailing spaces
                *op++ = 0; // terminate it
            }
            else if (*argc)
            {                         // otherwise we have two delimiters in a row (except for the first argument)
                argv[(*argc)++] = op; // create a null argument to go between the two delimiters
                *op++ = 0;            // and terminate it
            }

            inarg = false;
            if (*argc >= maxargs)
                SyntaxError();
            ;
            argv[(*argc)++] = op; // save the pointer for this delimiter
            *op++ = *tp++;        // copy the token or char (always one)
            *op++ = 0;            // terminate it
            continue;
        }

        // check if we have a THEN or ELSE token and if so flag that a command should be next
        if (*tp == then_tkn || *tp == else_tkn)
            expect_cmd = true;

        // remove all spaces (outside of quoted text and bracketed text)
        if (!inarg && *tp == ' ')
        {
            tp++;
            continue;
        }

        // not a special char so we must start a new argument
        if (!inarg)
        {
            if (*argc >= maxargs)
                SyntaxError();
            ;
            argv[(*argc)++] = op; // save the pointer for this arg
            inarg = true;
        }

        // if an opening bracket '(' copy everything until we hit the matching closing bracket
        // this includes special characters such as , and ; and keeps track of any nested brackets
        if (*tp == '(' || ((tokentype(*tp) & T_FUN) && !expect_cmd))
        {
            int x;
            x = (getclosebracket(tp) - tp) + 1;
            memcpy(op, tp, x);
            op += x;
            tp += x;
            continue;
        }

        // if quote mark (") copy everything until the closing quote
        // this includes special characters such as , and ;
        // the tokenise() function will have ensured that the closing quote is always there
        if (*tp == '"')
        {
            do
            {
                *op++ = *tp++;
                if (*tp == 0)
                    SyntaxError();
                ;
            } while (*tp != '"');
            *op++ = *tp++;
            continue;
        }

        // anything else is just copied into the argument
        *op++ = *tp++;
        if (expect_cmd && tp[-1] >= C_BASETOKEN && *tp >= C_BASETOKEN)
            *op++ = *tp++; // copy rest of command token (not after a SUB name, which can be one letter)
        expect_cmd = false;
    }
    if (expect_bracket && *tp != ')')
        SyntaxError();
    ;
    while (op - 1 > argbuf && *(op - 1) == ' ')
        --op; // trim any trailing spaces on the last argument
    *op = 0;  // terminate the last argument
    if (*argc < maxargs) // after a trailing delimiter, argc > k && *argv[k + 1] reads this entry: "", not stack
        argv[*argc] = op;
}

static void MIPS16 display_string(const char *s, bool fill)
{
    // Indent each line by one space.
    if (CurrentX == 0)
        DisplayPutC(' ');

    // Display characters one at a time,
    for (const char *p = s; *p; ++p)
    {
        if (CurrentX + gui_font_width >= HRes)
        {
            DisplayPutC(' '); // Leave one space at the end of each line and wrap to the next.
            DisplayPutC(' '); // Indent each new line by one space.
            if (*p == ' ')
                continue; // Skip first space on each new line.
        }
        DisplayPutC(*p);
    }

    // Fill to the end of the line with spaces.
    if (fill)
    {
        while (CurrentX + gui_font_width <= HRes)
            DisplayPutC(' ');
        CurrentX = 0;
        CurrentY += gui_font_height;
    }
}

/**
 * Displays an error message with context on the display.
 *
 * @param  line_num   The error line,
 *                    -1 for the LIBRARY,
 *                    -2 when error occurs at the prompt.
 * @param  line_txt   The text of the line that caused the error.
 * @param  error_msg  The error message.
 */
void MIPS16 LCD_error(int line_num, const char *line_txt, const char *error_msg)
{
    if (HRes == 0)
        return; // No display configured.

    // Always write error to the actual display.
    restorepanel();

    // Store current property display values.
    const unsigned char old_console = Option.DISPLAY_CONSOLE;
    const int old_font = gui_font;
    const int old_fcolour = gui_fcolour;
    const int old_bcolour = gui_bcolour;

    // Override properties required by DisplayPutC.
    const int font = 1;
    Option.DISPLAY_CONSOLE = 1;
    SetFont(font);
    gui_fcolour = 0xEE4B2B; // Bright Red.
    gui_bcolour = 0x0;

    // Display the error message halfway down the display (approx.)
    const int chars_per_line = (HRes / gui_font_width) - 2;
    int num_lines = 2;
    num_lines += strlen(error_msg) / chars_per_line;
    if (strlen(error_msg) % chars_per_line > 0)
        num_lines++;
    num_lines += strlen(line_txt) / chars_per_line;
    if (strlen(line_txt) % chars_per_line > 0)
        num_lines++;
    CurrentX = 0;
    CurrentY = (VRes / 2) - (num_lines * gui_font_height / 2);

    display_string("", true);
    display_string("ERROR: ", false);
    display_string(error_msg, true);
    if (*line_txt)
    {
        char buf[32];
        if (line_num == -1)
        {
            sprintf(buf, "[LIBRARY] ");
        }
        else
        {
            sprintf(buf, "[%d] ", line_num);
        }
        display_string(buf, false);
        display_string(line_txt, true);
    }
    display_string("", true);

    // Restore display property values.
    SetFont(old_font);
    PromptFont = old_font;
    Option.DISPLAY_CONSOLE = old_console;
    gui_fcolour = old_fcolour;
    gui_bcolour = old_bcolour;
    Display_Refresh();
}
// throw an error
// displays the error message and aborts the program
// the message can contain variable text which is indicated by a special character in the message string
//  $ = insert a string at this place
//  @ = insert a character
//  % = insert a number
// the optional data to be inserted is the second argument to this function
// this uses longjump to skip back to the command input and cleanup the stack
void MIPS16 error(char *msg, ...)
{
    /* tstr was historically STRINGSIZE*2 (512 B) to leave room for
       worst-case format expansion before the message is truncated to
       MAXERRMSG (64 B). In practice no caller chains multiple '$'
       substitutions of full-length strings — the realistic ceiling is
       one '$' of STRINGSIZE bytes plus literal glue. Halving the
       buffer saves 256 B from the deepest stack frame on every error
       path, which matters on the RP2350 builds where stack is tight. */
    char *p, *tp, tstr[STRINGSIZE];
    va_list ap;
    /* LIST ALL #n etc: the message is for the console, never the printer or file, and an error skipped (ON ERROR
       SKIP/IGNORE) that abandons the command ends its redirection too.  Only one skipped deeper down, inside a BASIC
       the command runs (LIST PINS', which skips the pins it cannot read), leaves the command going on to #n. */
    if (ConsoleRedirect && !(OptionErrorSkip && OptionErrorSkip <= 100000 && ExecDepth > ConsoleRedirectDepth))
        ConsoleRedirect = 0;
    // an error part way through a flash write (tokenise() in SaveProgramToFlash,
    // say) would print with the interrupts off: USB stops and core 0 hangs
    if (irqs_off_pico)
        enable_interrupts_pico();
#if defined(PICOMITE) || defined(HDMI)
    FlashHold = 0; // (and core 1 let back into the flash: no write is under way now, and core 1 would wait for ever)
#endif
    SymPreparing = 0; // (see PrepareProgram)
    ScrewUpTimer = 0;
    XmodemOver();
#ifdef USE_THREADS
    ThreadErrorRelease(); // (the network or Bluetooth, if this thread's command had it: Thread.c)
#endif
#ifdef PICOMITEWEB
    WebInCallback = 0; // (an error raised in a callback leaves the radio's poll by longjmp: net/WiFi.c)
#endif
#ifdef PICOMITEVGA
    // SAVE IMAGE reads the layer with the frame while it writes the rows (FileIO.c): a write error part way
    // (a full or missing drive) left it on, and every later read of a VGA/HDMI display with a layer had the layer too
    mergedread = 0;
#endif
#if defined(PICOMITEVGA) || defined(GUICONTROLS)
    CursorSuspend = false; // as the GUI cursor, which SAVE IMAGE (and a GUI control's redraw) holds still
#endif
    // first build the error message in the global string MMErrMsg
    if (MMerrno == 0)
        MMerrno = 16; // indicate an error
    // record the line number for MM.ERRLINE now - the ON ERROR SKIP/IGNORE
    // longjmp below leaves before the error-print code that normally derives
    // it.  CountLines resolves a mid-line pointer to its containing line, so
    // no line-start fixup is needed just to count.  The +1 gives the same
    // 1-based number as the printed [n] prefix.
    if (CurrentLinePtr && CurrentLinePtr >= ProgMemory && CurrentLinePtr < ProgMemory + MAX_PROG_SIZE)
        MMerrline = CountLines(CurrentLinePtr) + 1;
    else
        MMerrline = 0;             // immediate mode or the library
    memset(tstr, 0, sizeof(tstr)); // clear any previous string
    if (*msg)
    {
        va_start(ap, msg);
        while (*msg)
        {
            tp = &tstr[strlen(tstr)]; // point to the end of the string
            if (*msg == '$')          // insert a string, spelling out any symbols (see Symbols.h)
            {
                char *a = va_arg(ap, char *);
                int room = sizeof(tstr) - 1 - (tp - tstr);
                int n = SymExpand((unsigned char *)tp, (unsigned char *)a, strlen(a), room);
                if (n < 0)
                    strncpy(tp, a, room);
                else
                    tp[n] = 0;
            }
            else if (*msg == '@') // insert a character
                *tp = (va_arg(ap, int));
            else if (*msg == '%') // insert an integer
                IntToStr(tp, va_arg(ap, int), 10);
            else if (*msg == '~') // insert a long long integer
                IntToStr(tp, va_arg(ap, int64_t), 10);
            else if (*msg == '\\') // insert a long long integer
                IntToStr(tp, va_arg(ap, int64_t), 16);
            else if (*msg == '|') // insert an integer
                strcpy(tp, PinDef[va_arg(ap, int)].pinname);
            else if (*msg == '&') // insert a float
                FloatToStr(tp, va_arg(ap, double), 0, STR_AUTO_PRECISION, ' ');
            else
                *tp = *msg;
            msg++;
        }
    }

    // copy the error message into the global MMErrMsg truncating at any tokens or if the string is too long
    for (p = MMErrMsg, tp = tstr; *tp < 127 && (tp - tstr) < MAXERRMSG - 1;)
        *p++ = *tp++;
    *p = 0;
    if (optionlogging)
    {
        lfs_file_t lfs_file;
        // the message and CR-LF only (sizeof wrote the whole buffer, and a zero after the CR-LF)
        if (lfs_file_open(&lfs, &lfs_file, "log.txt", LFS_O_WRONLY | LFS_O_APPEND | LFS_O_CREAT) >= 0)
        {
            lfs_file_write(&lfs, &lfs_file, MMErrMsg, strlen(MMErrMsg));
            lfs_file_write(&lfs, &lfs_file, "\r\n", 2);
            lfs_file_close(&lfs, &lfs_file);
        }
    }
    // Clean up after an error in DefinedSubFun, and in each call that one was an argument of
    int level = g_LocalIndex, calls = DefinedSubFunMem != 0;
    while (DefinedSubFunMem)
    {
        if (level != DefinedSubFunLocalIndex)
        {
            ClearVars(level, true);
#ifdef SUBPROFILE
            LeaveLocalFrame(); // unwind the partially-entered frame
#endif
        }
        level = DefinedSubFunLocalIndex;
        gosubindex--;
        if (DefinedSubFunMem == 2)
            DefinedSubFunMem = 0; // (a compiled call: no block)
        else
        { // free the string arguments copied so far and the argument block itself, or each skipped error leaks them
          // (about 2.8 KB on the RP2040).  The static block goes only with the call that has it: an error skipped in
          // a FUNCTION leaves it to the call that the FUNCTION is an argument of
            struct s_callblock *block = (struct s_callblock *)DefinedSubFunMem;
            for (int i = 0; i < MAX_ARG_COUNT; i++)
                if ((block->argtype[i] & T_STR) && !(block->argtype[i] & T_PTR) && block->argval[i].s != NULL)
                    FreeMemorySafe((void **)&block->argval[i].s);
            CallArgsDone(block);
        }
    }
    if (calls)
        g_LocalIndex = level; // the level of the statement that made them (CONTINUE's too)
    if (OptionErrorSkip && OptionErrorSkip <= 100000)
    { // if OPTION ERROR SKIP/IGNORE is in force
        EscapeOff &= LEVELBIT - 1; // (its own argument's and deeper ones': RawString)
#ifdef PICOMITEWEB
        ExplicitOff &= LEVELBIT - 1;
#endif
        PrintAbandoned(); // (the PRINT that it ended)
        longjmp(ErrNext, 1);
    }
#ifdef PICOMITE
    multicore_fifo_push_blocking(0xFF);
    busy_wait_ms(mergetimer + 200);
    if (mergerunning)
    {
        SoftReset(SOFT_RESET);
    }
#endif
    if (OptionErrorSkip > 100000)
    {
        SoftReset(SOFT_RESET);
    }
    /* Refresh the option struct from flash for a clean state, but keep the
       live hardware reality (runtime CPU SPEED / RESOLUTION changes) —
       unlike boot, execution continues on the reconfigured hardware. */
    ReloadOptionsKeepLive();
    OptionConsole = 1;
    if (Option.DISPLAY_CONSOLE)
    {
        OptionConsole = 3;
#ifdef PICOMITEVGA
        WriteBuf = (unsigned char *)FRAMEBUFFER;
        DisplayBuf = (unsigned char *)FRAMEBUFFER;
#else
        restorepanel();
#endif // we now have CurrentLinePtr pointing to the start of the line
        SetFont(PromptFont);
        gui_fcolour = PromptFC;
        gui_bcolour = PromptBC;
        if ((DISPLAY_TYPE == SCREENMODE2 || DISPLAY_TYPE == SCREENMODE4 || DISPLAY_TYPE == SCREENMODE5) && gui_font_width > 6)
        {
            SetFont((6 << 4) | 1);
            PromptFont = (6 << 4) | 1;
        }
        else
        {
#ifdef HDMI
            if (((FullColour) || DISPLAY_TYPE == SCREENMODE3) && gui_font_width > 8)
            {
                SetFont(1);
                PromptFont = 1;
            }
            else if (gui_font_width > 16)
            {
                SetFont((2 << 4) | 1);
                PromptFont = (2 << 4) | 1;
            }
#else
            if (gui_font_width > 8)
            {
                SetFont(1);
                PromptFont = 1;
            }
#endif
        }
        if (DISPLAY_TYPE == Option.DISPLAY_TYPE)
        {
            SetFont(Option.DefaultFont);
            PromptFont = Option.DefaultFont;
        }
        LoadedFontEnd(); // the message is in the prompt's font 8, not the program's (Draw.c)
        if (CurrentX != 0)
            MMPrintString("\r\n"); // error message should be on a new line
    }
    int suppress_error_output = 0;
#ifdef MMBASIC_FM
    suppress_error_output = fm_suppress_error_output;
#endif
    if (!suppress_error_output)
    {
        if (MMCharPos > 1)
            MMPrintString("\r\n");
    }
    int line_num = -2;
    if (CurrentLinePtr)
    {
        tp = p = (char *)ProgMemory;
        if (LibPresent() && CurrentLinePtr < LibMemory + MAX_PROG_SIZE)
            tp = p = (char *)LibMemory;
        // if(*CurrentLinePtr != T_NEWLINE && CurrentLinePtr < ProgMemory + MAX_PROG_SIZE) {
        if (*CurrentLinePtr != T_NEWLINE && ((CurrentLinePtr < ProgMemory + MAX_PROG_SIZE) || (LibPresent() && CurrentLinePtr < LibMemory + MAX_PROG_SIZE)))
        {
            // normally CurrentLinePtr points to a T_NEWLINE token but in this case it does not
            // so we have to search for the start of the line and set CurrentLinePtr to that
            while (*p != 0xff)
            {
                while (*p)
                    p++; // look for the zero marking the start of an element
                if (p >= (char *)CurrentLinePtr || p[1] == 0)
                { // the previous line was the one that we wanted
                    CurrentLinePtr = (unsigned char *)tp;
                    break;
                }
                if (p[1] == T_NEWLINE)
                {
                    tp = ++p; // save because it might be the line we want
                    p++;      // Phase A1: step over skip byte
                }
                p++; // step over the zero marking the start of the element
                skipspace(p);
                if (p[0] == T_LABEL)
                    p += p[1] + 2; // skip over the label
            }
        }

        // we now have CurrentLinePtr pointing to the start of the line
        //        dump(CurrentLinePtr, 80);
        llist(tknbuf, CurrentLinePtr);
        p = (char *)tknbuf;
        skipspace(p);
        if (CurrentLinePtr >= ProgMemory && CurrentLinePtr < ProgMemory + MAX_PROG_SIZE)
        {
            line_num = CountLines(CurrentLinePtr);
            StartEditPoint = CurrentLinePtr;
            StartEditChar = 0;
        }
        else
        {
            line_num = -1;
        }
    }

    // Print the line.
    if (!suppress_error_output && line_num != -2)
    {
        /* Print prefix and source line as separate calls so the source
           line (up to STRINGSIZE bytes) doesn't have to fit into tstr
           alongside the prefix — keeps tstr small without truncating
           the user's line. */
        if (line_num == -1)
        {
            MMPrintString("[LIBRARY] ");
        }
        else
        {
#ifdef USE_THREADS
            char prefix[24]; // ("[#16:65535] ")
#else
            char prefix[16];
#endif
#ifdef USE_THREADS
            if (ThreadNumber()) // a thread other than the main program: [#n:line], as the CMM2's TRACE (Thread.c)
                snprintf(prefix, sizeof(prefix), "[#%d:%d] ", ThreadNumber(), line_num + 1);
            else
#endif
            snprintf(prefix, sizeof(prefix), "[%d] ", line_num + 1);
            MMPrintString(prefix);
        }
        MMPrintString(p);
        MMPrintString("\r\n");
    }

    // Print the error message.
    if (!suppress_error_output && *MMErrMsg)
    {
        snprintf(tstr, sizeof(tstr), "Error : %s\r\n", MMErrMsg);
    }
    else if (!suppress_error_output)
    {
        snprintf(tstr, sizeof(tstr), "Error");
    }
    if (!suppress_error_output)
        MMPrintString(tstr);
#ifndef PICOMITEVGA
    if (!suppress_error_output && !Option.DISPLAY_CONSOLE && Option.DISPLAY_TYPE > I2C_PANEL)
    {
        int width = Option.Width;
        int height = Option.Height;
        LCD_error(line_num, p, MMErrMsg);
        Option.Width = width;
        Option.Height = height;
    }

#endif
    cmdline = NULL;
    do_end(false);
#ifdef MMBASIC_FM
    if (fm_program_launched_from_fm)
    {
        fm_error_location_valid = 0;
        fm_error_line = 0;
        fm_error_char = 0;
        fm_error_file[0] = 0;

        if (line_num > 0 && fm_last_launched_bas[0])
        {
            fm_error_location_valid = 1;
            fm_error_line = line_num + 1;
            fm_error_char = StartEditChar;
            strncpy(fm_error_file, fm_last_launched_bas, sizeof(fm_error_file) - 1);
            fm_error_file[sizeof(fm_error_file) - 1] = 0;
        }

        if (*MMErrMsg)
        {
            if (fm_error_location_valid)
            {
                if (fm_error_char > 0)
                    snprintf(fm_relaunch_status, sizeof(fm_relaunch_status), "Error: %s (F4 line %d col %d)", MMErrMsg, fm_error_line, fm_error_char + 1);
                else
                    snprintf(fm_relaunch_status, sizeof(fm_relaunch_status), "Error: %s (F4 line %d)", MMErrMsg, fm_error_line);
            }
            else
            {
                snprintf(fm_relaunch_status, sizeof(fm_relaunch_status), "Error: %s", MMErrMsg);
            }
        }
        else
        {
            if (fm_error_location_valid)
            {
                if (fm_error_char > 0)
                    snprintf(fm_relaunch_status, sizeof(fm_relaunch_status), "Error (F4 line %d col %d)", fm_error_line, fm_error_char + 1);
                else
                    snprintf(fm_relaunch_status, sizeof(fm_relaunch_status), "Error (F4 line %d)", fm_error_line);
            }
            else
            {
                strcpy(fm_relaunch_status, "Error");
            }
        }
        fm_relaunch_status_valid = 1;
        CurrentLinePtr = NULL;
        cmdline = (unsigned char *)"";
    }
#endif
    longjmp(mark, 1); // jump back to the input prompt
}
void SyntaxError(void)
{
    error("Invalid syntax");
}
const char *const errorstring[] = {
    "",                                                            // 0
    "Not available on this display",                               // 1
    "Argument count",                                              // 2
    "PIO 0 not available",                                         // 3
    "PIO 1 not available",                                         // 4
    "PIO 2 not available",                                         // 5
    "Invalid variable",                                            // 6
    "Object % does not exist",                                     // 7
    "Invalid configuration",                                       // 8
    "Invalid pin",                                                 // 9
    "Invalid in a program",                                        // 10
    "Invalid on this display",                                     // 11
    "Pin not set for PWM",                                         // 12
    "No memory allocated for GUI controls",                        // 13
    "String length",                                               // 14
    "Overflow",                                                    // 15
    "Array size mismatch",                                         // 16
    "Array size",                                                  // 17
    "File number",                                                 // 18
    "File number is not open",                                     // 19
    "Expected a number",                                           // 20
    "Number out of bounds",                                        // 21
    "Cannot change a constant",                                    // 22
    "Destination array too small",                                 // 23
    "Already Set to pin %",                                        // 24
    "Library is using Slot % ",                                    // 25
    "% is invalid (valid is % to %)",                              // 26
    "Pin %/| is in use",                                           // 27
    "Insufficient data",                                           // 28
    "Not enough memory",                                           // 29
    "RTC not responding",                                          // 30
    "Already open",                                                // 31
    "Insufficient space in array",                                 // 32
    "Maximum % characters",                                        // 33
    "Coordinates",                                                 // 34
    "Argument 1 must be integer array",                            // 35
    "Unknown command",                                             // 36
    "Invalid buffer",                                              // 37
    "Frame buffer not created",                                    // 38
    "Variable > 255",                                              // 39
    "Invalid for this screen mode",                                // 40
    "Argument % must be a 5 element floating point array",         // 41
    "Pin $ is not off or an ADC input",                            // 42
    "Pin %/| is not off or an output",                             // 43
    "SYSTEM I2C not configured",                                   // 44
    "System SPI not configured",                                   // 45
    "Illegal escape sequence, use CHR$(0) for the Null character", // 46
    "Struct member arrays not supported for this command",         // 47
    "Not enough memory for % bytes",                               // 48
};
void StandardError(int n)
{
    error((char *)errorstring[n]);
}
void StandardErrorParam(int n, int m)
{
    error((char *)errorstring[n], m);
}
void StandardErrorParam2(int n, int m, int l)
{
    error((char *)errorstring[n], m, l);
}
void StandardErrorParamS(int n, char *m)
{
    error((char *)errorstring[n], m);
}

void StandardErrorParam3(int n, int m, int l, int h)
{
    error((char *)errorstring[n], m, l, h);
}

/**********************************************************************************************
 Routines to convert floats and integers to formatted strings
 These replace the sprintf() libraries with much less flash usage
**********************************************************************************************/

#define IntToStrBufSize 65

// convert a integer to a string.
// sstr is a buffer where the chars are to be written to
// sum is the number to be converted
// base is the numbers base radix (10 = decimal, 16 = hex, etc)
// if base 10 the number will be signed otherwise it will be unsigned
void MIPS16 IntToStr(char *strr, long long int nbr, unsigned int base)
{
    int i, negative;
    unsigned char digit;
    unsigned long long int sum;
    extern long long int llabs(long long int n);

    unsigned char str[IntToStrBufSize];

    if (nbr < 0 && base == 10)
    { // we can have negative numbers in base 10 only
        nbr = llabs(nbr);
        negative = true;
    }
    else
        negative = false;

    // this generates the digits in reverse order
    sum = (unsigned long long int)nbr;
    i = 0;
    do
    {
        digit = sum % base;
        if (digit < 0xA)
            str[i++] = '0' + digit;
        else
            str[i++] = 'A' + digit - 0xA;
        sum /= base;
    } while (sum && i < IntToStrBufSize);

    if (negative)
        *strr++ = '-';

    // we now need to reverse the digits into their correct order
    for (i--; i >= 0; i--)
        *strr++ = str[i];
    *strr = 0;
}

// convert an integer to a string padded with a leading character
// p is a pointer to the destination
// nbr is the number to convert (can be signed in which case the number is preceeded by '-')
// padch is the leading padding char (usually a space)
// maxch is the desired width of the resultant string (incl padding chars)
// radix is the base of the number.  Base 10 is signed, all others are unsigned
// Special case (used by FloatToStr() only):
//     if padch is negative and nbr is zero prefix the number with the - sign
void MIPS16 IntToStrPad(char *p, long long int nbr, signed char padch, int maxch, int radix)
{
    int j;
    char sign, buf[IntToStrBufSize];

    sign = 0;
    if ((nbr < 0 && radix == 10) || padch < 0)
    {               // if the number is negative or we are forced to use a - symbol
        sign = '-'; // set the sign
        nbr *= -1;  // convert to a positive nbr
        padch = abs(padch);
    }
    else
    {
        if (nbr >= 0 && maxch < 0 && radix == 10) // should we display the + sign?
            sign = '+';
    }

    IntToStr(buf, nbr, radix);
    if (sign == '-' && *buf == '-') // (-2^63, which has no positive: its sign is put in below, before any zeros)
        memmove(buf, buf + 1, strlen(buf));
    j = abs(maxch) - strlen(buf); // calc padding required
    if (j <= 0)
        j = 0;
    else
        memset(p, padch, abs(maxch)); // fill the buffer with the padding char
    if (sign != 0)
    { // if we need a sign
        if (j == 0)
            j = 1; // make space if necessary
        if (padch == '0')
            p[0] = sign; // for 0 padding the sign is before the padding
        else
            p[j - 1] = sign; // for anything else the padding is before the sign
    }
    strcpy(&p[j], buf);
}

// convert a float to a string including scientific notation if necessary
// p is the buffer to store the string
// f is the number
// m is the nbr of chars before the decimal point (if negative print the + sign)
// n is the nbr chars after the point
//     if n == STR_AUTO_PRECISION we should automatically determine the precision
//     if n is negative always use exponential format
// ch is the leading pad char
void MIPS16 FloatToStr(char *p, MMFLOAT f, int m, int n, unsigned char ch)
{
    int exp, trim = false, digit;
    MMFLOAT rounding;
    char *pp;
    if (isinf(f) || isnan(f))
    { // the code below cannot format these: -INF printed garbage, and hung the RP2040
        strcpy(p, isnan(f) ? "NAN" : (f > 0 ? "INF" : "-INF"));
        return;
    }
    ch &= 0x7f; // make sure that ch is an ASCII char
    if (f == 0)
        exp = 0;
    else
        exp = floor(log10(fabs(f))); // get the exponent part
    if (((fabs(f) < 0.0001 || fabs(f) >= 1000000) && f != 0 && (n == STR_AUTO_PRECISION || n == STR_FLOAT_PRECISION)) || n < 0 ||
        f >= 9223372036854775808.0 || f < -9223372036854775808.0) // (2^63: the digits before the point go through a 64 bit integer, issue #186)
    {
        // we must use scientific notation
        if (exp < -300) // (10 ^ -308 is the smallest that has all its digits: in two steps below that)
        {
            f *= 1e300;
            f /= pow(10, exp + 300);
        }
        else
            f /= pow(10, exp); // scale the number to 1.2345
        if (n < 0)
            n = -n; // negative indicates always use exponantial format
        // 10 (log10 was a hair low), or 10 once it is rounded to the digits shown: -1E15 was -10e+14, 9.99999999999E20 10e+20
        if (fabs(f) + 0.5 / pow(10, n == STR_AUTO_PRECISION ? STR_SIG_DIGITS : n == STR_FLOAT_PRECISION ? STR_FLOAT_DIGITS : n) >= 10)
        {
            f /= 10;
            exp++;
        }
        FloatToStr(p, f, m, n, ch); // recursively call ourself to convert that to a string
        p = p + strlen(p);
        *p++ = 'e'; // add the exponent
        if (exp >= 0)
        {
            *p++ = '+';
            IntToStrPad(p, exp, '0', 2, 10); // add a positive exponent
        }
        else
        {
            *p++ = '-';
            IntToStrPad(p, exp * -1, '0', 2, 10); // add a negative exponent
        }
    }
    else
    {
        // we can treat it as a normal number

        // first figure out how many decimal places we want.
        // n == STR_AUTO_PRECISION means that we should automatically determine the precision
        if (n == STR_AUTO_PRECISION)
        {
            trim = true;
            n = STR_SIG_DIGITS - exp;
            if (n < 0)
                n = 0;
        }
        if (n == STR_FLOAT_PRECISION)
        {
            trim = true;
            n = STR_FLOAT_DIGITS - exp;
            if (n < 0)
                n = 0;
        }

        // calculate rounding to hide the vagaries of floating point
        if (n > 0)
            rounding = 0.5 / pow(10, n);
        else
            rounding = 0.5;
        if (f > 0)
            f += rounding; // add rounding for positive numbers
        if (f < 0)
            f -= rounding; // add rounding for negative numbers

        // convert the digits before the decimal point
        if ((int)f == 0 && f < 0)
            IntToStrPad(p, 0, -ch, m, 10); // convert -0 incl padding if necessary
        else
            IntToStrPad(p, f, ch, m, 10); // convert the integer incl padding if necessary
        p += strlen(p);                   // point to the end of the integer
        pp = p;

        // convert the digits after the decimal point
        if (f < 0)
            f = -f; // make the number positive
        if (n > 0)
        {                  // if we need to have a decimal point and following digits
            *pp++ = '.';   // add the decimal point
            f -= floor(f); // get just the fractional part
            while (n--)
            {
                f *= 10;
                digit = floor(f); // get the next digit for the string
                f -= digit;
                *pp++ = digit + '0';
            }

            // if we do not have a fixed number of decimal places step backwards removing trailing zeros and the decimal point if necessary
            while (trim && pp > p)
            {
                pp--;
                if (*pp == '.')
                    break;
                if (*pp != '0')
                {
                    pp++;
                    break;
                }
            }
        }
        *pp = 0;
    }
}

/**********************************************************************************************
Various routines to clear memory or the interpreter's state
**********************************************************************************************/

// P6 F2: after ClearVars freed a local below one that stays (a deeper level's
// local, left by an error, under a local of the level that goes on): keep the
// ones that stay, in order.  The list's length.  (In flash: only after errors.)
static int __attribute__((noinline)) LocalListCompact(void)
{
    int i, top;
    for (i = 0, top = 0; i < g_hashlistpointer; i++)
        if (g_hashlist[i].level != -1)
            g_hashlist[top++] = g_hashlist[i];
    return top;
}

/***********************************************************************************************
 * FUNCTION: ClearVars() - Clear or delete variables
 *
 * Changes from original:
 * - MAXVARS/2 replaced with maxlocalvars for local variable range checks
 * - Local variable loop now goes from 0 to maxlocalvars-1
 * - Global variable section starts at maxlocalvars instead of MAXVARS/2
 ***********************************************************************************************/
#if defined(PICOMITEWEB) && !defined(rp2350)
void MIPS32 ClearVars(int level, bool all)
#else
void MIPS32 __not_in_flash_func(ClearVars)(int level, bool all)
#endif
{
    int i, top, compact, hashcurrent;

    // first delete the local variables at that level or greater: the top of the
    // local stack, newest first (P6 F2; the order puts SymL's shadows back right)
    if (level)
    {
        top = g_hashlistpointer;
        compact = 0;
        for (i = g_hashlistpointer - 1; i >= 0; i--)
        {
            if (g_hashlist[i].level >= level)
            {
                hashcurrent = g_hashlist[i].hash;
                // Free memory for strings, arrays, and structs (but not pointers to caller's data)
#ifdef STRUCTENABLED
                if (((VREC(hashcurrent)->type & T_STR) || DimIsAllocated(RAW_DIM((*VREC(hashcurrent)), 0)) || (VREC(hashcurrent)->type & T_STRUCT)) && !(VREC(hashcurrent)->type & T_PTR) && ((uint32_t)VREC(hashcurrent)->val.s < (uint32_t)MMHeap + heap_memory_size) && ((uint32_t)VREC(hashcurrent)->val.s >= (uint32_t)MMHeap) && !VAR_INLINE_STR(VREC(hashcurrent)))
#else
                if (((VREC(hashcurrent)->type & T_STR) || DimIsAllocated(RAW_DIM((*VREC(hashcurrent)), 0))) && !(VREC(hashcurrent)->type & T_PTR) && ((uint32_t)VREC(hashcurrent)->val.s < (uint32_t)MMHeap + heap_memory_size) && ((uint32_t)VREC(hashcurrent)->val.s >= (uint32_t)MMHeap) && !VAR_INLINE_STR(VREC(hashcurrent)))
#endif
                {
                    FreeMemorySafe((void **)&VREC(hashcurrent)->val.s);
                    // free any memory (if allocated)
                }
#ifdef rp2350
#ifdef STRUCTENABLED
                if (((VREC(hashcurrent)->type & T_STR) || DimIsAllocated(RAW_DIM((*VREC(hashcurrent)), 0)) || (VREC(hashcurrent)->type & T_STRUCT)) && !(VREC(hashcurrent)->type & T_PTR) && ((uint32_t)VREC(hashcurrent)->val.s >= (uint32_t)PSRAMbase && (uint32_t)VREC(hashcurrent)->val.s < (uint32_t)PSRAMbase + PSRAMsize))
#else
                if (((VREC(hashcurrent)->type & T_STR) || DimIsAllocated(RAW_DIM((*VREC(hashcurrent)), 0))) && !(VREC(hashcurrent)->type & T_PTR) && ((uint32_t)VREC(hashcurrent)->val.s >= (uint32_t)PSRAMbase && (uint32_t)VREC(hashcurrent)->val.s < (uint32_t)PSRAMbase + PSRAMsize))
#endif
                {
                    FreeMemorySafe((void **)&VREC(hashcurrent)->val.s); // free any memory (if allocated)
                }
#endif
                g_hashlist[i].level = -1;
                SymLocalFreed(hashcurrent); // its name's binding goes back to the local it hid
                memset(VREC(hashcurrent), 0, sizeof(struct s_vartbl));
                g_Localvarcnt--;
                g_varcnt = g_Globalvarcnt + g_Localvarcnt; // (CSUBs read it)
                if (i == top - 1)
                    top--; // still the top of the stack
                else
                    compact = 1; // below one that stays: a deeper level's local left by an error
            }
        }
        if (compact)
            top = LocalListCompact(); // (the old walk let them fall off the list)
        g_hashlistpointer = top;
        if (LiveLocals > top)
            LiveLocals = top; // (a call typed at the prompt clears those a break left)
        g_localtop = top ? g_hashlist[top - 1].hash + 1 : LocalBase;
    }
    else
    {
        for (i = 0; i < MAXVARS; i++) // CHANGED: still scans entire table (locals + globals)
        {
            if (!VarRecordReal(VREC(i)))
                continue; // a free or blocked global slot: a placeholder, nothing of its own
                          // Free memory for strings, arrays, and structs (but not pointers)
#ifdef STRUCTENABLED
            if (((VREC(i)->type & T_STR) || DimIsAllocated(RAW_DIM((*VREC(i)), 0)) || (VREC(i)->type & T_STRUCT)) && !(VREC(i)->type & T_PTR))
#else
            if (((VREC(i)->type & T_STR) || DimIsAllocated(RAW_DIM((*VREC(i)), 0))) && !(VREC(i)->type & T_PTR))
#endif
            {
                if ((uint32_t)VREC(i)->val.s >= (uint32_t)MMHeap && (uint32_t)VREC(i)->val.s < (uint32_t)MMHeap + heap_memory_size && !VAR_INLINE_STR(VREC(i)))
                {
                    FreeMemorySafe((void **)&VREC(i)->val.s); // free any memory (if allocated)
                }
            }
#ifdef rp2350
            if (all)
            {
#ifdef STRUCTENABLED
                if (((VREC(i)->type & T_STR) || DimIsAllocated(RAW_DIM((*VREC(i)), 0)) || (VREC(i)->type & T_STRUCT)) && !(VREC(i)->type & T_PTR))
#else
                if (((VREC(i)->type & T_STR) || DimIsAllocated(RAW_DIM((*VREC(i)), 0))) && !(VREC(i)->type & T_PTR))
#endif
                {
                    if ((uint32_t)VREC(i)->val.s >= (uint32_t)PSRAMbase && (uint32_t)VREC(i)->val.s < (uint32_t)PSRAMbase + PSRAMsize)
                    {
                        FreeMemorySafe((void **)&VREC(i)->val.s); // free any memory (if allocated)
                    }
                }
            }
#endif
            if (i < maxlocalvars)
                memset(VREC(i), 0, sizeof(struct s_vartbl)); // (a global's record goes with its chunk)
        }
        VarRecordsReset(); // every global slot free again, the records to be used again
        SymBindReset();    // every global binding has gone with its variable (see Symbols.h)
    }
    // then step through the for...next table and remove any loops at the level or greater
    for (i = 0; i < g_forindex; i++)
    {
        if (g_forstack[i].level >= level)
        {
            g_forindex = i;
            break;
        }
    }

    // also step through the do...loop table and remove any loops at the level or greater
    for (i = 0; i < g_doindex; i++)
    {
        if (g_dostack[i].level >= level)
        {
            g_doindex = i;
            break;
        }
    }

    if (level != 0)
        return;

    ContinuePoint = NULL; // (typed at the prompt: a program that stopped cannot go on without its variables)
    g_forindex = g_doindex = 0;
    g_LocalIndex = 0;  // signal that all space is to be cleared
    ClearTempMemory(); // clear temp string space
    // we can now delete all variables by zeroing the counters
    g_Localvarcnt = 0;
    g_Globalvarcnt = 0;
    g_varcnt = 0;
    g_OptionBase = 0;
    g_DimUsed = false;
    g_hashlistpointer = 0;
    LiveLocals = 0;
    g_localtop = LocalBase;
#ifdef SUBPROFILE
    ResetLocalFrames(); // discard all per-frame side-index state
#endif
}

// P6 F2: the local stack's next slot, after a context's table and list were
// copied back (above every listed local, whatever order they were made in)
void LocalTopRestore(void)
{
    g_localtop = LocalBase;
    for (int k = 0; k < g_hashlistpointer; k++)
        if (g_hashlist[k].hash + 1 > g_localtop)
            g_localtop = g_hashlist[k].hash + 1;
}
void MIPS16 cmd_localvars(unsigned char *p)
{
    if (g_Globalvarcnt || g_Localvarcnt)
        error("Variables already declared");
    int i = getint(p, 32, MAXLOCALLIST);
    maxlocalvars = i;
#ifdef USE_THREADS
    LocalLimit = i;
#endif
    maxglobalvars = MAXVARS - i;
    InitVarSlots(); // the slots each side of the new split
}

int GetLocalVarHashSize(void) // the local region's size (OPTION LOCAL VARIABLES)
{
    return maxlocalvars;
}

// For a command that keeps a pointer to the variable it was given, for an
// interrupt, a callback, DMA or a later statement to use: call it straight after
// the findvar or parse*array that found the variable (g_VarIndex), with what that
// returned.  A LOCAL's entry is cleared and its data freed when its SUB returns,
// while the pointer would still be used.  A parameter or a STATIC is a local that
// points at another variable's data: it is allowed when that is a global's.
int IsGlobalData(void *data)
{
    if (g_VarIndex >= maxlocalvars)
        return true; // a global
    if (VREC(g_VarIndex)->type & T_PTR)
    {
        unsigned char *d = (unsigned char *)data;
        for (int k = 0; k < g_varmem.chunks; k++)
            if (d >= (unsigned char *)g_varmem.chunk[k] && d < (unsigned char *)(g_varmem.chunk[k] + VARCHUNK))
                return true; // inside a global's record: a scalar's value, or a short string
        for (int i = maxlocalvars; i < MAXVARS; i++)
            if (VREC(i)->name[0] != 0 && VREC(i)->type != T_BLOCKED && VREC(i)->val.s == d)
                return true; // a global array's or string's data, passed whole
    }
    return false;
}
void RequireGlobal(void *data)
{
    if (!IsGlobalData(data))
        error("Must be a global variable");
}

int GetGlobalVarHashSize(void)
{
    return maxglobalvars;
}
/* ERASE and REDIM give a variable's memory back, so they are refused where something still has its address (Peter,
   30 Dec 2026; as the CMM2's):
   - while a FUNCTION runs, in it or in a SUB it calls: the statement that called it may have found the address of an
     element already (a(1) = Grow() stored its value in memory that was given back);
   - for a variable, or an element, that a SUB still running was given as an argument: its parameter points there. */
int LiveCalls = 0, LiveLocals = 0; // see LiveFromHere()
void MIPS16 EraseAllowed(void)
{
    for (int k = LiveCalls; k < gosubindex; k++)
        if (gosubstack[k] == NULL)
            error("Invalid in a function"); // (a FUNCTION's frame: cmd_endfun)
}
// The calls and the locals below these are over, though they are still there: an error, a break or END left them for
// CONTINUE. Set at each prompt and before MM.END; RUN and CONTINUE put them back to 0.
void MIPS16 LiveFromHere(void)
{
    LiveCalls = gosubindex;
    LiveLocals = g_hashlistpointer;
    Printing = NULL; // (nor does a PRINT that one of them was in go on)
}
// the block of the heap or the PSRAM that the variable r has its data in, or NULL
unsigned char *MIPS16 VarData(struct s_vartbl *r)
{
#ifdef STRUCTENABLED
    if (!((r->type & (T_STR | T_STRUCT)) || DimIsAllocated(RAW_DIM((*r), 0))) || (r->type & T_PTR) || VAR_INLINE_STR(r))
#else
    if (!((r->type & T_STR) || DimIsAllocated(RAW_DIM((*r), 0))) || (r->type & T_PTR) || VAR_INLINE_STR(r))
#endif
        return NULL;
    return r->val.s;
}
// and its size: 0 if it has none
static int MIPS16 VarBlock(struct s_vartbl *r, unsigned char **data)
{
    *data = VarData(r);
    return *data ? MemSize(*data) : 0;
}
// the variable that the address p is in, or -1
int MIPS16 VarAt(const void *p)
{
    unsigned char *data;
    for (int i = 0; i < MAXVARS; i++)
    {
        if (!VarRecordReal(VREC(i)))
            continue;
        uint32_t size = VarBlock(VREC(i), &data);
        if ((uint32_t)p - (uint32_t)VREC(i) < sizeof(struct s_vartbl) || (uint32_t)p - (uint32_t)data < size)
            return i;
    }
    return -1;
}
// is the block at p the program's: a variable's data, a chunk of variables' records, or a string it is working with
bool MIPS16 VarOwns(const void *p)
{
    extern int g_StrTmpIndex;
    int i;
    for (i = 0; i < g_varmem.chunks; i++)
        if (p == g_varmem.chunk[i])
            return true;
    for (i = 0; i < (int)(sizeof(g_varmem.lchunk) / sizeof(g_varmem.lchunk[0])); i++)
        if (p == g_varmem.lchunk[i])
            return true;
    for (i = 0; i < g_StrTmpIndex; i++)
        if (p == g_StrTmp[i])
            return true;
    for (i = 0; i < MAXVARS; i++)
        if (VarRecordReal(VREC(i)) && p == VarData(VREC(i)))
            return true;
    return false;
}
static bool MIPS16 VarInUse(int slot, int from) // a global's slot: does a running SUB's parameter point at it
{
    struct s_vartbl *r = VREC(slot);
    unsigned char *data = NULL;
    int size = VarBlock(r, &data);
    for (int k = g_hashlistpointer - 1; k >= from; k--)
    {
        struct s_vartbl *l = VREC(g_hashlist[k].hash);
        if (!(l->type & T_PTR))
            continue;
        if (l->val.s >= (unsigned char *)r && l->val.s < (unsigned char *)(r + 1))
            return true; // (a number, or a short string)
        if (size && l->val.s >= data && l->val.s < data + size)
            return true;
    }
    return false;
}
// the FORs that count in the n bytes at p, which are to be given back, are over. They stay on the stack with no variable:
// their NEXT is an error, and EXIT FOR still leaves that loop and not the one around it. One left by a GOTO goes when its FOR
// is run again (ForPush, Commands.c)
static void MIPS16 ForsEnd(const unsigned char *p, int n)
{
    for (int i = 0; i < g_forindex; i++)
        if ((unsigned char *)g_forstack[i].var >= p && (unsigned char *)g_forstack[i].var < p + n)
            g_forstack[i].var = NULL;
}
// ERASE and REDIM: those that count in the global in slot, or in an element or a member of it (their NEXT went on counting
// in the memory given back, which could be another variable's by then)
static void MIPS16 VarLoopsEnd(int slot)
{
    unsigned char *data = NULL;
    int size;
    if (g_forindex == 0)
        return;
    ForsEnd((unsigned char *)VREC(slot), sizeof(struct s_vartbl));
    size = VarBlock(VREC(slot), &data);
    if (size)
        ForsEnd(data, size);
}
/* ERASE, REDIM and CLEAR: what goes on after its command with the address of a variable of the program (see RequireGlobal)
   went on in the memory given back, which could be another variable's by then: refused until that has ended. Each asks Kept
   of the addresses it has. */
static uint32_t KeptAt, KeptSize;
bool Kept(const volatile void *q)
{
    return (uint32_t)q - KeptAt < KeptSize;
}
static const char *MIPS16 KeptBy(void)
{
    for (int i = 0; i <= MAXPID; i++)
        if (PIDchannels[i].interrupt != NULL && Kept(PIDchannels[i].PIDparams))
            return "PID";
    if (AudioKeeps())
        return "PLAY";
#ifdef PICOMITEWEB
    if (TCPClientKeeps())
        return "WEB TCP CLIENT";
#endif
    if (ExtKeeps())
        return ExtKeeps();
    if (DmaKeeps())
        return "PIO DMA";
#ifdef GUICONTROLS
    if (GuiKeeps())
        return "GUI LISTBOX"; // (the last: see ContextTake)
#endif
    return NULL;
}
const char *MIPS16 AnyKept(void) // what uses any of the variables, or NULL
{
    KeptAt = 1;
    KeptSize = 0xFFFFFFFF;
    return KeptBy();
}
const char *MIPS16 KeptIn(int slot) // and what uses that one
{
    const char *by;
    unsigned char *data;
    if (!VarRecordReal(VREC(slot)))
        return NULL;
    KeptAt = (uint32_t)VREC(slot);
    KeptSize = sizeof(struct s_vartbl);
    if ((by = KeptBy()) != NULL)
        return by;
    KeptSize = VarBlock(VREC(slot), &data);
    KeptAt = (uint32_t)data;
    return KeptBy();
}
static void MIPS16 NotKept(int slot, const char *name)
{
    const char *by = KeptIn(slot);
    if (by)
        error("$ is in use by $", name, by);
}
void MIPS16 NoneKept(void)
{
    const char *by = AnyKept();
    if (by)
        error("A variable is in use by $", by);
}
/***********************************************************************************************
 * FUNCTION: erase(char *p) - Erase named global variables
 *
 * Bug fixes from original:
 * 1. Use isnameend() instead of isnamechar() to preserve type suffixes
 * 2. Add memory bounds checking before freeing (heap and PSRAM)
 * 3. Add PSRAM support for RP2350
 * 4. Cache strlen() result to avoid redundant calls
 *
 * Changes for differential split:
 * - Search range changed from MAXVARS/2..MAXVARS to maxlocalvars..MAXVARS
 * - Wrap calculation changed from MAXVARS/2 to maxlocalvars
 ***********************************************************************************************/
uint32_t erase(char *p, bool nofree)
{
    int j, k, len;
    char *s, *x;
    uint32_t addr = 0;
    len = strlen(p);
    while (len > 0 && !isnamechar(p[strlen(p) - 1])) // CHANGED: was !isnamechar(p[strlen(p)-1])
    {
        p[--len] = 0; // CHANGED: decrement len and use it
    }

    makeupper((unsigned char *)p);
    for (j = maxlocalvars; j < MAXVARS; j++) // CHANGED: was MAXVARS/2
    {
        s = p;
        x = (char *)VREC(j)->name;
        len = strlen(p);
        while (len > 0 && *s == *x)
        { // compare the variable to the name that we have
            len--;
            s++;
            x++;
        }
        if (!(len == 0 && (*x == 0 || strlen(p) == MAXVARLEN)))
            continue;
        // found the variable
        if (VarInUse(j, LiveLocals))
            error("$ is in use by a subroutine", p); // (one still running was given it as an argument)
        NotKept(j, p);
        if (ContinuePoint && VarInUse(j, 0))
            ContinuePoint = NULL; // (typed at the prompt: that SUB cannot go on)
        VarLoopsEnd(j);

        // BUG FIX: Add bounds checking before freeing memory
        // Handle strings, arrays, and struct variables (but not pointers)
#ifdef STRUCTENABLED
        if (((VREC(j)->type & T_STR) || DimIsAllocated(RAW_DIM((*VREC(j)), 0)) || (VREC(j)->type & T_STRUCT)) && !(VREC(j)->type & T_PTR))
#else
        if (((VREC(j)->type & T_STR) || DimIsAllocated(RAW_DIM((*VREC(j)), 0))) && !(VREC(j)->type & T_PTR))
#endif
        {
            addr = (uint32_t)VREC(j)->val.s; // ADDED: get address once

            if (!nofree)
            {
                // Check if in heap
                if (addr >= (uint32_t)MMHeap && addr < (uint32_t)MMHeap + heap_memory_size && !VAR_INLINE_STR(VREC(j)))
                {
                    FreeMemorySafe((void **)&VREC(j)->val.s);
                }
#ifdef rp2350
                // BUG FIX: Add PSRAM support for RP2350
                else if (addr >= (uint32_t)PSRAMbase && addr < (uint32_t)PSRAMbase + PSRAMsize)
                {
                    FreeMemorySafe((void **)&VREC(j)->val.s);
                }
#endif
            }
            VREC(j)->val.s = NULL;
        }

        k = j + 1;
        if (k == MAXVARS)
            k = maxlocalvars;                           // CHANGED: was MAXVARS/2
        VarRecordRelease(j, VREC(k)->type != T_NOTYPE); // blocked if a probe may have passed it
        g_Globalvarcnt--;
        g_varcnt = g_Globalvarcnt + g_Localvarcnt; // (CSUBs read it)
        DoFastForget(j);                           // a DO condition that pointed at this variable must evaluate again
        SymBindForgetSlot(j);                      // and so must a binding to it (see Symbols.h)
        break;
    }
    if (j == MAXVARS)
        error("Cannot find $", p);
    return addr;
}

// clear all stack pointers (eg, FOR/NEXT stack, DO/LOOP stack, GOSUB stack, etc)
// this is done at the command prompt or at any break
void MIPS16 ClearStack(void)
{
    NextData = 0;
    NextDataLine = ProgMemory;
    g_forindex = 0;
    g_doindex = 0;
    gosubindex = 0;
    LiveCalls = 0;
    g_LocalIndex = 0;
    g_TempMemoryIsChanged = true; // signal that temporary memory should be checked
    InterruptReturn = NULL;
    PauseInterrupted = false; // a PAUSE whose interrupt ended in an error is never resumed
    IfResume = NULL;
    Printing = NULL;
    EscapeOff = 0; // (a FUNCTION in such an argument can RUN a program)
#ifdef PICOMITEWEB
    ExplicitOff = 0;
#endif
}

// clear the runtime (eg, variables, external I/O, etc) includes ClearStack() and ClearVars()
// this is done before running a program
void MIPS16 ClearRuntime(bool all)
{
    int i;
    THREADS_END(); // the program's threads end with it (Thread.c)
    /* Profiling buffers were allocated from the BASIC variable pool via
     * GetMemory().  ClearRuntime() is about to wipe that pool, so we must
     * release our references first - otherwise the pointers stay valid in
     * C but the bytes get recycled for user variables, and END prints
     * garbage.  ProfilingFree() NULLs the pointers; if profiling stays on,
     * ResetPerfCounters()/ProfilingAlloc() will reallocate before RUN.   */
    ProfilingFree();
    RamLibRelease(); /* a RAM library lasts until END or the next RUN */
    /* Reset the master flag so a program WITHOUT "OPTION PROFILING ON"
     * runs un-profiled even if a previous run enabled it.  The program's
     * own OPTION line (if present) executes after ClearRuntime and will
     * re-enable + reallocate the buffers.                                */
    g_option_profiling = 0;
#ifdef PICOMITEWEB
    if (TCPstate)
    {
        TCP_SERVER_T *state = (TCP_SERVER_T *)TCPstate;
        for (int i = 0; i < MaxPcb; i++)
        {
            if (state->client_pcb[i] && state->telnet_pcb_no != i)
                tcp_server_close(state, i);
            if (state->buffer_recv[i])
                FreeMemorySafe((void **)&state->buffer_recv[i]);
            state->inttrig[i] = 0;
            state->sent_len[i] = 0;
            state->recv_len[i] = 0;
            state->to_send[i] = 0;
        }
    }
    optionsuppressstatus = 0;
#endif
    CloseAllFiles();
    ClearExternalIO(); // this MUST come before InitHeap(true)
    {
        /* A CSUB's interrupt vectors and INTERRUPT's SUB point into the program
           that set them: the next program must not inherit a tick or a pin edge
           that calls into wherever that code was. */
        extern unsigned int CFuncmSec, CFuncInt1, CFuncInt2, CFuncInt3, CFuncInt4;
        extern char *CSubInterrupt;
        extern volatile bool CSubComplete;
        CFuncmSec = CFuncInt1 = CFuncInt2 = CFuncInt3 = CFuncInt4 = (unsigned int)NULL;
        CSubInterrupt = NULL;
        CSubComplete = 0;
    }
    ClearStack();
    clearrepeat();
    OptionExplicit = false;
    OptionEscape = false;
    OptionConsole = 3;
    DefaultType = T_NBR;
    SymBindGlobalsChanged(); // what an unsuffixed name may bind to (see Symbols.h)
    ds18b20Timers = NULL;    // InitHeap(true) will recover the memory allocated to this array
    findlabel(NULL);         // clear the label cache
    OptionErrorSkip = 0;
    optionangle = 1.0;
#ifndef PICOMITEMIN
    PrintScreenOn = PrintScreenPending = false; // OPTION PRINTSCREEN is set by the program itself
#endif
    useoptionangle = false;
    optionfulltime = false;
    optionfastaudio = 0;
    optionlogging = false;
#if PICOMITERP2350
    if (Option.DISPLAY_TYPE >= NEXTGEN)
    {
        Option.Refresh = 1;
        if (Option.DISPLAY_TYPE == ILI9488BUFF || Option.DISPLAY_TYPE == ILI9488PBUFF)
            init_RGB332_to_RGB888_LUT();
        else if ((Option.DISPLAY_TYPE & 0xFC) == SSD1963_5_12BUFF || (Option.DISPLAY_TYPE & 0xFC) == SSD1963_5_BUFF)
            init_RGB332_to_RGB888_LUT_SSD();
        else
            init_RGB332_to_RGB565_LUT();
    }
#endif
/*frame
    frame=NULL;
    outframe=NULL;
*/
#ifndef PICOMITEVGA
    if (ScrollLCD == ScrollLCDSPISCR)
    {
        ScrollStart = 0;
        spi_write_command(CMD_SET_SCROLL_START);
        spi_write_data(0);
        spi_write_data(0);
    }
    if (ScrollLCD == ScrollSSD1963) // (was a second ScrollLCDSPISCR, so a parallel SSD1963's scroll was never reset)
    {
        ScrollStart = 0;
        WriteComand(CMD_SET_SCROLL_START);
        WriteData(0);
        WriteData(0);
    }
#if PICOMITERP2350
    if (ScrollLCD == ScrollLCDMEM332)
    {
        ScrollStart = 0;
        multicore_fifo_push_blocking(7);
        multicore_fifo_push_blocking((uint32_t)0);
    }
#endif
#if PICOMITERP2350
    if (SSD16TYPE || Option.DISPLAY_TYPE == IPS_4_16 || SPI480 || Option.DISPLAY_TYPE >= SSD1963_5_12BUFF)
#else
    if (SSD16TYPE || Option.DISPLAY_TYPE == IPS_4_16 || SPI480)
#endif
        clear320(); // (the buffered SSD1963s too: nothing ended their OPTION LCD320)
#endif
    MMerrno = 0; // clear the error flags
    MMerrline = 0;
    *MMErrMsg = 0;
    if (all)
    { // OPTION LOCAL VARIABLES belongs to the program that set it, as OPTION EXPLICIT does
      // (not on CHAIN, whose saved variables were placed with the split in force)
        maxlocalvars = MAXLOCALVARS;
#ifdef USE_THREADS
        LocalLimit = MAXLOCALVARS;
#endif
        maxglobalvars = MAXGLOBALVARS;
        ChainedProgram = false; // a new program, not a chained one (see Commands.c)
    }
    ClearVars(0, true);
#ifdef HAS_TURTLE  // (every build with Turtle.c, from CMakeLists.txt: a list here left out the HDMI builds with WiFi)
    turtle_free(); // Free turtle state before heap is wiped
#endif
#if defined(PICOMITEVGA) || defined(GUICONTROLS)
    /* The mouse-cursor's save buffer is GetMemory()'d from the BASIC
       heap. InitHeap(true) below recycles that pool, so we must drop
       our reference first — otherwise the next CursorErase would
       restore stale pixels from a buffer the heap has handed back to
       a user variable. CursorOnHeapWipe() also clears cursor_painted
       so the next refresh starts from a clean state. */
    CursorOnHeapWipe();
#endif
    InitHeap(true);
#ifdef STRUCTENABLED
    // After InitHeap, all heap memory tracking is reset. The g_structtbl pointers
    // now point to memory without valid allocation tracking. We must NULL them
    // WITHOUT calling FreeMemorySafe, because FreeMemory would corrupt the heap
    // when it tries to walk the (now zeroed) allocation bitmap.
    for (i = 0; i < MAX_STRUCT_TYPES; i++)
    {
        g_structtbl[i] = NULL;
    }
    g_structcnt = 0;
#endif
    m_alloc(all ? M_VAR : M_LIMITED);
    VarChunkSeed(); // the first chunk of globals' records (see MMBasic.h)
    memset(cmdlinebuff, 0, sizeof(cmdlinebuff));
    memset(datastore, 0, sizeof(struct sa_data) * RestoreLimit);
    restorepointer = 0;
    g_flag = 0;
    g_varcnt = 0;
    CurrentLinePtr = ContinuePoint = NULL;
    ContinueLocalIndex = 0;
    for (i = 0; i < MAXSUBFUN; i++)
        subfun[i] = NULL;
    /* and so has the name index's count of them: NameIndexRebuild (SaveContext, as EDIT FILE
       from the file manager does after the FM's ClearRuntime) read the names of NameSubs
       SUBs from these NULLs, at address 2, and stopped with "Program damaged: symbol table" */
    NameSubs = 0;
#ifdef GUICONTROLS
    for (i = 1; i < Option.MaxCtrls; i++)
    {
        memset(&Ctrl[i], 0, sizeof(struct s_ctrl));
        Ctrl[i].state = Ctrl[i].type = 0;
        Ctrl[i].s = NULL;
    }
#endif
}

// clear everything including program memory (includes ClearStack() and ClearRuntime(true))
// this is used before loading a program
void MIPS16 ClearProgram(bool psram)
{
    //    InitHeap(true);
    LoadedFontFree(); // (before m_alloc clears the heap it is in)
    TTFDrop();
    unsigned char *selected = FontTable[gui_font >> 4];
    initFonts();
    FontsChanged(selected);
    ClearVars(0, true);
    m_alloc(psram ? M_PROG : M_LIMITED); // init the variables for program memory
#if PICOMITERP2350
    if (Option.DISPLAY_TYPE >= VGA222 && WriteBuf)
        FreeMemorySafe((void **)&WriteBuf);
#endif
    /* Drop the IF/ELSEIF/ELSE/ENDIF jump table BEFORE ClearRuntime wipes
     * the heap tracking — otherwise iftab would be a dangling pointer. */
    IfTableFree();
    ClearRuntime(true);
    //    ProgMemory[0] = ProgMemory[1] = ProgMemory[3] = ProgMemory[4] = 0;
    PSize = 0;
    StartEditPoint = NULL;
    StartEditChar = 0;
    ProgramChanged = false;
    TraceOn = false;
    // Note: g_structtbl is cleared by ClearRuntime->InitHeap path
    // No need to free here as InitHeap wipes the heap tracking
}

// round a float to an integer
#if LOWRAM
int FloatToInt32(MMFLOAT x)
{
#else
int __not_in_flash_func(FloatToInt32)(MMFLOAT x)
{
#endif
    if (isnan(x) || x < LONG_MIN - 0.5 || x > LONG_MAX + 0.5) // NaN fails every comparison
        error("Number too large");
    return (x >= 0 ? (int)(x + 0.5) : (int)(x - 0.5));
}

#if LOWRAM
long long int FloatToInt64(MMFLOAT x)
{
#else
long long int __not_in_flash_func(FloatToInt64)(MMFLOAT x)
{
#endif
    // NaN fails every comparison, and 2^63 itself is out of range: as a double
    // the old bound 0x7fffffffffffffff + 0.5 rounded to 2^63 and let it through
    if (isnan(x) || x < -9223372036854775808.0 || x >= 9223372036854775808.0)
        error("Number too large");
    if ((x < -0xfffffffffffff) || (x > 0xfffffffffffff))
        return (long long int)(x);
    else
        return (x >= 0 ? (long long int)(x + 0.5) : (long long int)(x - 0.5));
}

/***************************************************************************************************
 Common data marshalling for the I2C, SPI and ONEWIRE READ/WRITE commands.
 See the header comment in MMBasic.h for the three accepted argument forms.
 'argv'/'argc' are the caller's getcsargs() results, 'dataidx' is the argv index of the first data
 argument and 'len' is the declared number of items.
****************************************************************************************************/

// Gather 'len' values to transmit into buf[0..len-1].
void GetCommsTxData(unsigned char *argv[], int argc, int dataidx, int len, unsigned int *buf)
{
    void *ptr = NULL;
    int i;
    int useVar = 0;

    // A single data argument may be a string variable or a whole array referenced with empty
    // brackets.  Anything else (a list, a single expression, a single array element) is handled
    // as a list of expressions below.  Only the whole argument as a bare name or a name with ()
    // is probed: not an expression that starts with a name (a$ + b$ was sent as a$), nor a
    // FUNCTION's call, whose arguments findvar would evaluate as indices (issue #102)
    unsigned char *e = (argc == dataidx + 1 && isnamestart(*argv[dataidx])) ? skipvar(argv[dataidx], true) : NULL;
    if (e != NULL && *e == 0 && (e[-1] != ')' || e[-2] == '(') && FindSubFun(argv[dataidx], 1) < 0)
    {
        ptr = findvar(argv[dataidx], V_NOFIND_NULL | V_EMPTY_OK);
        if (ptr != NULL)
        {
            int t = VREC(g_VarIndex)->type;
            if (((t & T_STR) && DimIsScalar(RAW_DIM((*VREC(g_VarIndex)), 0))) ||
                (emptyarray && (t & (T_NBR | T_INT)) && DimIsRealArray(RAW_DIM((*VREC(g_VarIndex)), 0)) && DimIsEnd(RAW_DIM((*VREC(g_VarIndex)), 1))))
                useVar = 1;
            else
                ptr = NULL;
        }
    }

    if (!useVar)
    { // a list of expressions (also covers a single scalar or a single array element)
        if (len != ((argc - dataidx + 1) >> 1))
            StandardError(2);
        for (i = 0; i < len; i++)
            buf[i] = getinteger(argv[dataidx + i + i]);
        return;
    }

    CHECK_STRUCT_MEMBER_ARRAY(); // Struct member arrays not supported here
    if (VREC(g_VarIndex)->type & T_STR)
    { // string variable
        unsigned char *cptr = (unsigned char *)ptr;
        if (*cptr < len)
            StandardError(28);
        cptr++; // skip the length byte in a MMBasic string
        for (i = 0; i < len; i++)
            buf[i] = cptr[i];
    }
    else if (VREC(g_VarIndex)->type & T_NBR)
    { // float array
        if ((((MMFLOAT *)ptr - VREC(g_VarIndex)->val.fa) + len) > DimElements(RAW_DIM((*VREC(g_VarIndex)), 0)))
            StandardError(28);
        for (i = 0; i < len; i++)
            buf[i] = FloatToInt32(*((MMFLOAT *)ptr + i));
    }
    else
    { // integer array
        if ((((long long int *)ptr - VREC(g_VarIndex)->val.ia) + len) > DimElements(RAW_DIM((*VREC(g_VarIndex)), 0)))
            StandardError(28);
        for (i = 0; i < len; i++)
            buf[i] = (unsigned int)(*((long long int *)ptr + i));
    }
}

// Validate the destination(s) for 'len' received values and record them in 'dest'.
void GetCommsRxDest(unsigned char *argv[], int argc, int dataidx, int len, CommsRxDest *dest)
{
    void *ptr;
    dest->len = len;

    if (argc > dataidx + 1)
    { // a list of individual lvalues, one per received item (array elements allowed)
        if (len != ((argc - dataidx + 1) >> 1))
            StandardError(2);
        // Resolve each target now; variable storage is stable for the life of the command, whereas
        // argv (and its backing argbuf) may be freed before the values are stored.
        dest->list = GetTempMemory(len * sizeof(CommsRxItem));
        for (int i = 0; i < len; i++)
        {
            void *vp = findvar(argv[dataidx + i + i], V_FIND | V_EMPTY_OK);
            if (VREC(g_VarIndex)->type & T_CONST)
                StandardError(22);
            if (emptyarray) // a whole array is not a valid single list item
                StandardError(6);
            int t = FoundType(); // a structure member's own type
            if (!(t & (T_NBR | T_INT)))
                StandardError(6);
            dest->list[i].ptr = vp;
            dest->list[i].isint = (t & T_INT) ? 1 : 0;
        }
        dest->kind = COMMS_RXD_LIST;
        return;
    }

    // a single argument: a string, a whole array (empty brackets) or a single scalar / element
    ptr = findvar(argv[dataidx], V_FIND | V_EMPTY_OK);
    if (VREC(g_VarIndex)->type & T_CONST)
        StandardError(22);
    if (ptr == NULL)
        StandardError(6);
    CHECK_STRUCT_MEMBER_ARRAY(); // Struct member arrays not supported here
    int t = FoundType();         // a structure member's own type

    if (t & T_STR)
    {
        if (len < 1 || len > FoundSize()) // the string's LENGTH, not just 255
            StandardError(21);
        if (DimIsAllocated(RAW_DIM((*VREC(g_VarIndex)), 0)))
            StandardError(6);
        *(char *)ptr = len;
        dest->kind = COMMS_RXD_STRING;
        dest->ptr = (char *)ptr + 1; // skip the length byte
    }
    else if (t & T_NBR)
    {
        if (!DimIsEnd(RAW_DIM((*VREC(g_VarIndex)), 1)))
            StandardError(6);
        if (emptyarray)
        { // a whole array
            if ((((MMFLOAT *)ptr - VREC(g_VarIndex)->val.fa) + len) > DimElements(RAW_DIM((*VREC(g_VarIndex)), 0)))
                StandardError(32);
        }
        else
        { // a single scalar or array element
            if (len != 1)
                StandardError(6);
        }
        dest->kind = COMMS_RXD_FLOAT;
        dest->ptr = ptr;
    }
    else if (t & T_INT)
    {
        if (!DimIsEnd(RAW_DIM((*VREC(g_VarIndex)), 1)))
            StandardError(6);
        if (emptyarray)
        {
            if ((((long long int *)ptr - VREC(g_VarIndex)->val.ia) + len) > DimElements(RAW_DIM((*VREC(g_VarIndex)), 0)))
                StandardError(32);
        }
        else
        {
            if (len != 1)
                StandardError(6);
        }
        dest->kind = COMMS_RXD_INT;
        dest->ptr = ptr;
    }
    else
        StandardError(6);
}

// Scatter 'len' raw received values from buf[] into the destination described by 'dest'.
void PutCommsRxData(CommsRxDest *dest, unsigned int *buf)
{
    int i;
    switch (dest->kind)
    {
    case COMMS_RXD_FLOAT:
        for (i = 0; i < dest->len; i++)
            ((MMFLOAT *)dest->ptr)[i] = (MMFLOAT)buf[i];
        break;
    case COMMS_RXD_INT:
        for (i = 0; i < dest->len; i++)
            ((long long int *)dest->ptr)[i] = (long long int)buf[i];
        break;
    case COMMS_RXD_STRING:
        for (i = 0; i < dest->len; i++)
            ((char *)dest->ptr)[i] = (char)buf[i];
        break;
    case COMMS_RXD_LIST:
        for (i = 0; i < dest->len; i++)
        {
            if (dest->list[i].isint)
                *((long long int *)dest->list[i].ptr) = (long long int)buf[i];
            else
                *((MMFLOAT *)dest->list[i].ptr) = (MMFLOAT)buf[i];
        }
        break;
    }
}

// make a string uppercase
void __not_in_flash_func(makeupper)(unsigned char *p)
{
    while (*p)
    {
        *p = mytoupper(*p);
        p++;
    }
}

// find the value of a command token given its name
int GetCommandValue(unsigned char *n)
{
    int i;
    for (i = 0; i < CommandTableSize - 1; i++)
        if (str_equal(n, commandtbl[i].name))
            return i;
    error("Invalid statement in Type definition");
    return 0;
}

// find the value of a token given its name
int GetTokenValue(unsigned char *n)
{
    int i;
    for (i = 0; i < TokenTableSize - 1; i++)
        if (str_equal(n, tokentbl[i].name))
            return i + C_BASETOKEN;
    error("Internal fault 4(sorry)");
    return 0;
}

// skip to the end of a variable
unsigned char MIPS16 __not_in_flash_func (*skipvar)(unsigned char *p, int noerror)
{
    unsigned char *pp, *tp;
    int i;
    int inquote = false;

    int extra = 0; // characters a symbol stands for beyond its own bytes
    tp = p;
    // check the first char for a legal variable name
    skipspace(p);
    if (issymbol(*p))
    {
        // the name's length matters only if it could be too long
        if (SymLongest + (p - tp) + 2 > MAXVARLEN)
        {
            SymSpelling(p, &extra);
            extra -= symbolsize(*p);
        }
        p += symbolsize(*p);
    }
    else
    {
        if (!isnamestart(*p))
            return tp;

        do
        {
            p++;
        } while (isnamechar(*p));
    }

    // check the terminating char.
    if (*p == '$' || *p == '%' || *p == '!')
        p++;

    if (p - tp + extra > MAXVARLEN)
    {
        if (noerror)
            return p;
        error("Variable name too long");
    }

    pp = p;
    skipspace(pp);
    if (*pp == (unsigned char)'(')
        p = pp;
    if (*p == '(')
    {
        // this is an array

        p++;
        if (p - tp + extra > MAXVARLEN)
        {
            if (noerror)
                return p;
            error("Variable name too long");
        }

        // step over the parameters keeping track of nested brackets
        i = 1;
        while (1)
        {
            if (*p == '\"')
                inquote = !inquote;
            if (*p == 0)
            {
                if (noerror)
                    return p;
                error("Expected closing bracket");
            }
            if (!inquote)
            {
                if (*p == ')')
                    if (--i == 0)
                        break;
                if (*p == '(' || (tokentype(*p) & T_FUN))
                    i++;
            }
            p++;
        }
        p++; // step over the closing bracket
    }

#ifdef STRUCTENABLED
    // Handle struct member access (e.g., points(0).x or point.x or point.nested(1).x)
    // Note: The '.' may still be a literal char in the tokenized stream
    // Loop to handle multiple levels of nesting
    while (1)
    {
        pp = p;
        skipspace(pp);
        if (*pp != '.')
            break; // No more member access

        p = pp + 1; // skip the dot
        // skip the member name
        if (issymbol(*p))
            p += symbolsize(*p);
        else
        {
            if (!isnamestart(*p))
            {
                if (noerror)
                    return p;
                error("Expected member name after '.'");
            }
            do
            {
                p++;
            } while (isnamechar(*p));
        }
        // check for type suffix on member
        if (*p == '$' || *p == '%' || *p == '!')
            p++;
        // Check for array index on member (e.g., point.coords(0) or point.nested(1).x)
        pp = p;
        skipspace(pp);
        if (*pp == '(')
        {
            p = pp + 1;
            i = 1;
            inquote = false;
            while (1)
            {
                if (*p == '\"')
                    inquote = !inquote;
                if (*p == 0)
                {
                    if (noerror)
                        return p;
                    error("Expected closing bracket");
                }
                if (!inquote)
                {
                    if (*p == ')')
                        if (--i == 0)
                            break;
                    if (*p == '(' || (tokentype(*p) & T_FUN))
                        i++;
                }
                p++;
            }
            p++; // step over closing bracket
        }
        // Loop continues to check for another dot
    }
#endif

    return p;
}

// skip to the end of an expression (terminates on null, comma, comment or unpaired ')'
unsigned char __not_in_flash_func (*skipexpression)(unsigned char *p)
{
    int i, inquote;

    for (i = inquote = 0; *p; p++)
    {
        if (*p == '\"')
            inquote = !inquote;
        if (!inquote)
        {
            if (*p == ')')
                i--;
            if (*p == '(' || (tokentype(*p) & T_FUN))
                i++;
        }
        if (i < 0 || (i == 0 && (*p == ',' || *p == '\'')))
            break;
    }
    return p;
}

// find the next command in the program
// this contains the logic for stepping over a line number and label (if present)
// p is the current place in the program to start the search from
// CLine is a pointer to a char pointer which in turn points to the start of the current line for error reporting (if NULL it will be ignored)
// EOFMsg is the error message to use if the end of the program is reached
// returns a pointer to the next command
unsigned char __not_in_flash_func (*GetNextCommand)(unsigned char *p, unsigned char **CLine, unsigned char *EOFMsg)
{
    unsigned char c;
    unsigned char *line_start = NULL; // Phase B (B4): start of current line
    unsigned char line_skip = 0;      // Phase B (B4): its skip byte

    do
    {
        c = *p;

        if (c != T_NEWLINE)
        { // if we are not already at the start of a line
            // Phase B (B4): when the next "statement" on this line is a
            // comment ('), the rest of the line up to T_NEWLINE is comment
            // text.  Use the line skip byte (captured the last time we
            // crossed a T_NEWLINE) to jump straight to the next line
            // instead of byte-walking the comment.
            if (c == '\'' && line_start != NULL && line_skip >= 3 && line_skip != T_NEWLINE_SKIP_NONE && line_skip != 0xFF && line_start[line_skip] == T_NEWLINE)
            {
                p = line_start + line_skip;
                c = *p;
            }
            else
            {
                // Scan to end of element - look for the zero
                while (*p)
                    p++;
                p++; // step over the zero
                c = *p;
            }
        }

        if (c == 0)
        {
            if (EOFMsg == NULL)
                return p;
            error((char *)EOFMsg);
        }

        if (c == T_NEWLINE)
        {
            line_start = p; // Phase B (B4): remember for comment jump
            line_skip = p[1];
            if (CLine)
                *CLine = p; // pointer to the line for error reporting
            p += T_NEWLINE_HDR;
            c = *p;
        }

        if (c == T_LINENBR)
        {
            p += 3;
            c = *p;
        }

        skipspace(p);
        c = *p;

        if (c == T_LABEL)
        {                  // got a label
            p += p[1] + 2; // skip over the label
            skipspace(p);  // and any following spaces
            c = *p;
        }
    } while (c < C_BASETOKEN);

    return p;
}
// scans text looking for the matching closing bracket
// it will handle nested strings, brackets and functions
// it expects to be called pointing at the opening bracket or a function token
unsigned char __not_in_flash_func (*getclosebracket)(unsigned char *p)
{
    int i = 0;

    do
    {
        if (*p == 0)
            error("Expected closing bracket");

        // Handle quoted strings - skip them entirely
        if (*p == '\"')
        {
            p++;
            while (*p != '\"')
            {
                if (*p == 0)
                    error("Expected closing bracket");
                p++;
            }
            p++;
            continue;
        }

        // Check for closing bracket
        if (*p == ')')
            i--;
        // Check for opening bracket or function token
        else if (*p == '(' || (tokentype(*p) & T_FUN))
            i++;

        p++;
    } while (i);

    return p - 1;
}

// for an assignment written NAME(args) = value whose command token carries the '(' (MID$(, PIN(, MAP( ...):
// p is just after that '('.  Step over the arguments to the ')' that closes them (a string is skipped, a function
// token opens a bracket, as in getclosebracket) and return the value's text after the '=' that must follow it.
// The first '=' in the statement is no use: a comparison inside the brackets is the same token (issue #101)
unsigned char *GetAssignedValue(unsigned char *p)
{
    int depth = 1;
    for (;;)
    {
        if (*p == 0)
            SyntaxError();
        if (*p == '"')
        {
            while (*++p != '"')
                if (*p == 0)
                    SyntaxError();
        }
        else if (*p == ')')
        {
            if (--depth == 0)
                break;
        }
        else if (*p == '(' || (tokentype(*p) & T_FUN))
            depth++;
        p++;
    }
    p++;
    skipspace(p);
    if (tokenfunction(*p) != op_equal)
        SyntaxError();
    p++;
    skipspace(p);
    if (*p == 0)
        SyntaxError();
    return p;
}
// check that there is no excess text following an element
// will skip spaces and abort if a zero char is not found
void __not_in_flash_func(checkend)(unsigned char *p)
{
    skipspace(p);
    if (*p == '\'')
        return;
    if (*p)
        error("Unexpected text: $", p);
}

// check if the next text in an element (a basic statement) corresponds to an alpha string
// leading whitespace is skipped and the string must be terminated with a valid terminating
// character. Returns a pointer to the end of the string if found or NULL is not
unsigned char __not_in_flash_func (*checkstring)(unsigned char *p, unsigned char *tkn)
{
    skipspace(p); // skip leading spaces
    while (*tkn)
    {
        if (issymbol(*p))
        {
            // a name stored as a symbol matches if its spelling is the next
            // word of the keyword (see Symbols.h)
            const unsigned char *s;
            int len;
            s = SymSpelling(p, &len);
            while (len && *tkn && mytoupper(*tkn) == mytoupper(*s))
            {
                tkn++;
                s++;
                len--;
            }
            if (len)
                return NULL; // the name differs, or goes on past the keyword
            p += symbolsize(*p);
            continue;
        }
        if (mytoupper(*tkn) != mytoupper(*p))
            break;
        tkn++;
        p++;
    } // compare the strings
      //    if(*tkn == 0 && (*p == (unsigned char)' ' || *p == (unsigned char)',' || *p == (unsigned char)'\'' || *p == 0 || *p == (unsigned char)'('  || *p == (unsigned char)'=')) {
    if (*tkn == 0 && !isnamechar(*p))
    {
        skipspace(p);
        return p; // if successful return a pointer to the next non space character after the matched string
    }
    return NULL; // or NULL if not
}

/********************************************************************************************************************************************
A couple of I/O routines that do not belong anywhere else
*********************************************************************************************************************************************/

/********************************************************************************************************************************************
 string routines
 these routines form a library of functions for manipulating MMBasic strings.  These strings differ from ordinary C strings in that the length
 of the string is stored in the first byte and the string is NOT terminated with a zero valued byte.  This type of string can store the full
 range of binary values (0x00 to 0xff) in each character.
*********************************************************************************************************************************************/

// convert a MMBasic string to a C style string
// if the MMstr contains a null byte that byte is skipped and not copied
unsigned char __not_in_flash_func (*MtoC)(unsigned char *p)
{
    int i;
    unsigned char *p1, *p2;
    i = *p;
    p1 = p + 1;
    p2 = p;
    while (i)
    {
        if (p1)
            *p2++ = *p1;
        p1++;
        i--;
    }
    *p2 = 0;
    return p;
}

// convert a c style string to a MMBasic string
unsigned char __not_in_flash_func (*CtoM)(unsigned char *p)
{
    int len, i;
    unsigned char *p1, *p2;
    len = i = strlen((char *)p);
    if (len > MAXSTRLEN)
        error("String too long");
    p1 = p + len;
    p2 = p + len - 1;
    while (i--)
        *p1-- = *p2--;
    *p = len;
    return p;
}

// copy a MMBasic string to a new location

void __not_in_flash_func(Mstrcpy)(unsigned char *dest, unsigned char *src)
{
    int len = *src + 1;

    // Unroll for common small sizes
    if (likely(len <= 8))
    {
        for (int i = 0; i < len; i++)
            dest[i] = src[i];
    }
    else
    {
        memcpy(dest, src, len);
    }
}
// Optimized MMBasic string concatenate
void __not_in_flash_func(Mstrcat)(unsigned char *restrict dest, const unsigned char *restrict src)
{
    int src_len = *src;
    int dest_len = *dest;

    // Update destination length
    *dest = dest_len + src_len;

    // Copy source data to end of destination
    memcpy(dest + dest_len + 1, src + 1, src_len);
}

int __not_in_flash_func(Mstrcmp)(const unsigned char *s1, const unsigned char *s2)
{
    int len1 = *s1;
    int len2 = *s2;
    int min_len = (len1 < len2) ? len1 : len2;

    const unsigned char *p1 = s1 + 1;
    const unsigned char *p2 = s2 + 1;

    // Unroll first few iterations for better pipelining
    while (min_len >= 4)
    {
        if (p1[0] != p2[0])
            return (p1[0] > p2[0]) ? 1 : -1;
        if (p1[1] != p2[1])
            return (p1[1] > p2[1]) ? 1 : -1;
        if (p1[2] != p2[2])
            return (p1[2] > p2[2]) ? 1 : -1;
        if (p1[3] != p2[3])
            return (p1[3] > p2[3]) ? 1 : -1;
        p1 += 4;
        p2 += 4;
        min_len -= 4;
    }

    // Handle remainder
    while (min_len--)
    {
        if (*p1 != *p2)
            return (*p1 > *p2) ? 1 : -1;
        p1++;
        p2++;
    }

    // Length comparison
    return (len1 > len2) ? 1 : (len1 < len2) ? -1
                                             : 0;
}
////////////////////////////////////////////////////////////////////////////////////////////////////
// these library functions went missing in the PIC32 C compiler ver 1.12 and later
////////////////////////////////////////////////////////////////////////////////////////////////////

/*
 * mystrncasecmp.c --
 *
 *  Source code for the "mystrncasecmp" library routine.
 *
 * Copyright (c) 1988-1993 The Regents of the University of California.
 * Copyright (c) 1995-1996 Sun Microsystems, Inc.
 *
 * See the file "license.terms" for information on usage and redistribution of
 * this file, and for a DISCLAIMER OF ALL WARRANTIES.
 *
 * RCS: @(#) $Id: mystrncasecmp.c,v 1.3 2007/04/16 13:36:34 dkf Exp $
 */

/*
 * This array is designed for mapping upper and lower case letter together for
 * a case independent comparison. The mappings are based upon ASCII character
 * sequences.
 */

int __not_in_flash_func(str_equal)(const unsigned char *s1, const unsigned char *s2)
{
    if (mytoupper(*(unsigned char *)s1) != mytoupper(*(unsigned char *)s2))
        return 0;
    for (;;)
    {
        if (*s2 == '\0')
            return 1;
        s1++;
        s2++;
        if (mytoupper(*(unsigned char *)s1) != mytoupper(*(unsigned char *)s2))
            return 0;
    }
    return 0;
}
/*  @endcond */
