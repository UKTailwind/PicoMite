/*******************************************************************************************
 *
 *  Definitions used when calling MMBasic Interpreter API Functions from CFunctions
 *  For PicoMite MMBasic V6 (CallTable interface; all RP2040/RP2350 builds)
 *
 *  This file is public domain and may be used without license.
 *
 *  Use with AMRCFGENV144.bas
 *
 *  V1.6.2
 *  NB: Base address has changed from previous versions to match V5.07.05
 *  V1.6.3  struct option_s updated to match 5.07.05 as defined in fileIO.h
 *  V1.6.4  Additional links
 *  v1.6.5  Latest Beta29 and PICOMITEVGA PICOMITEWEB Compiled with GCC 11.2.1
 *  v1.6.6  Updated to match 5.07.07 and 5.07.08b5 updates for fixed IP address
 *  v1.6.7  Updated to match 5.07.08 release matches option_s and CSubComplete now char
 *  v2.0.0  Updated for MMBasic 6.00.00 and also for RP2350 chip.
 *          BaseAddress is different for PICO and PICO2 Set the correct #define
 *          Note: Use ? HEX$(MM.INFO(CALLTABLE)) to verify the location of the calltable.
 *          struct option_s updated to match v6.00.00RC15
 *  v2.0.1  struct option_s updated to match v6.00.01 Release
 *  v2.1.0  BaseAddress is now found at RUNTIME via the Cortex-M VTOR register
 *          (vector slot 7), published by the firmware. One compiled CSUB now runs
 *          on every variant and on both RP2040 and RP2350 - no per-chip address.
 *          Removed 14 wrapper macros that had no CallTable slot; DrawPixel added
 *          (implemented via DrawRectangle).
 *  v2.2.0  64-bit integer helpers LMul/LDiv/LMod/LShl/LAsr/LLsr (0x140-0x154) and
 *          memcpy/memset/memmove (0x158-0x160). On Cortex-M0+ these multiply,
 *          divide, modulo and variable-count shift operations are the only
 *          long long ones GCC cannot emit inline, and a CSUB links without
 *          libgcc; add, subtract, negate, compare, AND/OR/XOR and shifts by a
 *          constant all compile inline and need no vector. Define
 *          CSUB_MEM_SHIMS to get the memcpy/memset/memmove symbols the
 *          compiler calls by name.
 *  v2.3.0  MMBasic strings. MtoC/CtoM/Mstrcpy/Mstrcat/Mstrcmp (0x164-0x174)
 *          were already plain C and are exposed as they stand. StrLeft/
 *          StrRight/StrCase/StrMid/StrChar/StrFill (0x178-0x18C) are the
 *          bodies of LEFT$, RIGHT$, UCASE$/LCASE$, MID$, CHR$ and SPACE$/
 *          STRING$, split out of their fun_ wrappers so the interpreter and a
 *          CSUB share one implementation. An MMBasic string is a LENGTH BYTE
 *          followed by the data, not a C string.
 *  v2.4.0  Sync option_s and variable records with firmware. Append only
 *          three CSUB-safe, RP2040/RP2350-common CallTable entries:
 *          MMInkey (0x1C0), kbhitConsole (0x1C4), DrawRBox (0x1C8).
 *          TinyCC's pm_* name exports are a separate API, not CallTable slots.
 *  v2.4.0  CSubYield (0x1E4, merged V8.00.00b5 and later): THREAD YIELD from a CSUB.
 *          A CSUB runs whole within its statement, so a long one held every other
 *          BASIC thread until it returned; CSubYield() lets them run and returns
 *          when this thread's turn comes round (at once if none is ready, or in a
 *          program without threads). mmb2csub emits it for THREAD YIELD. Calling it
 *          on older firmware jumps through a slot past the table's end: do not.
 *
 ******************************************************************************************/
#include <stdint.h>	 /* option_s and the vector prototypes use int8_t/uint16_t/... */
#include <stdbool.h> /* and bool - both are freestanding headers, always available  */
#include <stddef.h>	 /* size_t, so the memcpy/memset/memmove shims match the builtins */

/* Compiled on the PicoMite itself (its C compiler: TCC, RUN "x.c", C CSUBs),
   the firmware predefines __PM_FIRMWARE__ and __PM_<macro> for each of its
   own build macros below, so option_s matches the firmware it runs on. */
#ifdef __PM_FIRMWARE__
#ifdef __PM_PICOMITE
#define PICOMITE
#endif
#ifdef __PM_PICOMITEVGA
#define PICOMITEVGA
#endif
#ifdef __PM_PICOMITEWEB
#define PICOMITEWEB
#endif
#ifdef __PM_PICOMITEHDMIWEB
#define PICOMITEHDMIWEB
#endif
#ifdef __PM_PICOMITEBT
#define PICOMITEBT
#endif
#ifdef __PM_PICOMITEBTH
#define PICOMITEBTH
#endif
#ifdef __PM_PICOMITEHDMIBTH
#define PICOMITEHDMIBTH
#endif
#ifdef __PM_PICOMITEPC3
#define PICOMITEPC3
#endif
#ifdef __PM_GUICONTROLS
#define GUICONTROLS
#endif
#ifdef __PM_PICORP2350
#define PICORP2350
#endif
#ifdef __PM_PICOMITERP2350
#define PICOMITERP2350 1
#endif
#else
/*** Uncomment one of these three  ***/
#define PICOMITE
// #define PICOMITEVGA
// #define PICOMITEWEB

/***  PICO2/RP2350 chip select - define it for every RP2350 build (PicoMite, VGA, HDMI,
 ***  WEB...) and comment it out for every RP2040 build.  It sets MAXDIM and the type of
 ***  s_vartbl.dims[] to match the firmware (RP2350: 5 x int, RP2040: 6 x short), so a
 ***  CSUB that reads a variable's record works only on the chip it was compiled for.  It no longer
 ***  affects the CallTable address, which is found at runtime via VTOR (see below) ***/
#define PICORP2350

/***  Uncomment this define if HDMI pins required  ***/
#define GUICONTROLS
#endif /* __PM_FIRMWARE__ */

/* For externally compiled RP2350 CSUBs PICORP2350 also selects the firmware's
   RP2350-specific option_s fields, as it already selects the variable record. */
#if defined(PICORP2350) && !defined(PICOMITERP2350)
#define PICOMITERP2350 1
#endif

/*****************************************************************************************/
#define MAXVARLEN 32 // maximum length of a variable name
#ifdef PICORP2350
#define MAXDIM 5 // maximum nbr of dimensions to an array
#define rp2350
#else
#define MAXDIM 6 // maximum nbr of dimensions to an array
#endif
#define MMFLOAT double
#define MAXKEYLEN 64
#define MAXSTRLEN 255          // maximum length of an MMBasic string
#define STRINGSIZE 256         // must be 1 more than MAXSTRLEN
#define STR_AUTO_PRECISION 999 // STR$/FORMAT$: as many digits as it takes

// Address of the API (Call) Table.
// Discovered at RUNTIME so one compiled CSUB runs on every PicoMite variant and
// on both RP2040 and RP2350 with no chip-/build-specific flash address baked in:
//   VTOR (the Cortex-M architectural register at 0xE000ED08) -> active vector
//   table -> reserved exception slot 7 (offset 0x1C), which the firmware fills
//   with the address of the CallTable at startup.
// NB: requires firmware that publishes slot 7 (it does so at the top of main()).
// NB: hot loops that call many vectors should cache the base once, e.g.
//     unsigned int base = BaseAddress;  then use (base + 0x90) etc.
// A CSUB built for the Colour Maximite 2 (armcfgen --cpu cortex-m7, mmb2csub --target cmm2: the only build with a
// double-precision FPU) uses slot 8 instead, where the CMM2 keeps its table in the hard-float convention. The CMM2's
// slot 7 holds the same table in the convention of a CSUB built for the PicoMite, so one of those runs there as well.
#if defined(__ARM_FP) && (__ARM_FP & 8)
#define BaseAddress (((unsigned int *)(*(unsigned int *)0xE000ED08))[8])
#else
#define BaseAddress (((unsigned int *)(*(unsigned int *)0xE000ED08))[7])
#endif

#define Vector_uSec (*(unsigned int *)(BaseAddress + 0x00))				   // void uSec(unsigned int us)
#define Vector_putConsole (*(unsigned int *)(BaseAddress + 0x04))		   // void putConsole(int C))
#define Vector_getConsole (*(unsigned int *)(BaseAddress + 0x08))		   // int getConsole(void)
#define Vector_ExtCfg (*(unsigned int *)(BaseAddress + 0x0C))			   // void ExtCfg(int pin, int cfg, int option)
#define Vector_ExtSet (*(unsigned int *)(BaseAddress + 0x10))			   // void ExtSet(int pin, int val)
#define Vector_ExtInp (*(unsigned int *)(BaseAddress + 0x14))			   // int ExtInp(int pin)
#define Vector_PinSetBit (*(unsigned int *)(BaseAddress + 0x18))		   // void PinSetBit(int pin, unsigned int offset)
#define Vector_PinRead (*(unsigned int *)(BaseAddress + 0x1C))			   // int PinRead(int pin)
#define Vector_MMPrintString (*(unsigned int *)(BaseAddress + 0x20))	   // void MMPrintString(char* s)
#define Vector_IntToStr (*(unsigned int *)(BaseAddress + 0x24))			   // void IntToStr(char *strr, long long int nbr, unsigned int base)
#define Vector_CheckAbort (*(unsigned int *)(BaseAddress + 0x28))		   // void CheckAbort(void)
#define Vector_GetMemory (*(unsigned int *)(BaseAddress + 0x2C))		   // void *GetMemory(size_t msize);
#define Vector_GetTempMemory (*(unsigned int *)(BaseAddress + 0x30))	   // void *GetTempMemory(int NbrBytes)
#define Vector_FreeMemory (*(unsigned int *)(BaseAddress + 0x34))		   // void FreeMemory(void *addr)
#define Vector_DrawRectangle *(unsigned int *)(BaseAddress + 0x38)		   // void DrawRectangle(int x1, int y1, int x2, int y2, int C))
#define Vector_DrawBitmap *(unsigned int *)(BaseAddress + 0x3c)			   // void DrawBitmap(int x1, int y1, int width, int height, int scale, int fg, int bg, unsigned char *bitmap )
#define Vector_DrawLine (*(unsigned int *)(BaseAddress + 0x40))			   // void DrawLine(int x1, int y1, int x2, int y2, int w, int C))
#define Vector_FontTable (*(unsigned int *)(BaseAddress + 0x44))		   // const unsigned char *FontTable[FONT_NBR]
// What SETPIN made each pin - EXT_DIG_IN, EXT_ANA_IN and the rest, indexed by pin
// number. The slot holds the array's ADDRESS, so the macro reads it live.
#define Vector_ExtCurrentConfig (*(unsigned int *)(BaseAddress + 0x48))	   // volatile int ExtCurrentConfig[NBRPINS + 1]
#define Vector_HRes (*(unsigned int *)(BaseAddress + 0x4C))				   // HRes
#define Vector_VRes (*(unsigned int *)(BaseAddress + 0x50))				   // VRes
#define Vector_SoftReset (*(unsigned int *)(BaseAddress + 0x54))		   // void SoftReset(void)
#define Vector_error (*(unsigned int *)(BaseAddress + 0x58))			   // void error(char *msg)
#define Vector_ProgFlash (*(unsigned int *)(BaseAddress + 0x5C))		   // ProgFlash
#define Vector_slotrec (*(unsigned int *)(BaseAddress + 0x60))			   // g_slotrec: the record of each variable number
#define Vector_varcnt (*(unsigned int *)(BaseAddress + 0x64))			   // g_varcnt
#define Vector_DrawBuffer *(unsigned int *)(BaseAddress + 0x68)			   // void DrawRectangle(int x1, int y1, int x2, int y2, int C))
#define Vector_ReadBuffer *(unsigned int *)(BaseAddress + 0x6c)			   // void DrawRectangle(int x1, int y1, int x2, int y2, int C))
#define Vector_FloatToStr (*(unsigned int *)(BaseAddress + 0x70))		   // convert a float to a string including scientific notation if necessary
#define Vector_ExecuteProgram (*(unsigned int *)(BaseAddress + 0x74))	   // void ExecuteProgram(char *fname)
#define Vector_CFuncmSec (*(unsigned int *)(BaseAddress + 0x78))		   // CFuncmSec
#define Vector_CFuncRam (*(unsigned int *)(BaseAddress + 0x7C))			   // StartOfCFuncRam
#define Vector_ScrollLCD *(unsigned int *)(BaseAddress + 0x80)			   // void scrollLCD(int lines, int blank)
#define Vector_IntToFloat (*(unsigned int *)(BaseAddress + 0x84))		   // MMFLOAT IntToFloat(long long int a)
#define Vector_FloatToInt (*(unsigned int *)(BaseAddress + 0x88))		   // long long int FloatToInt64(MMFLOAT x)
#define Vector_Option (*(unsigned int *)(BaseAddress + 0x8C))			   // Option
#define Vector_Sine (*(unsigned int *)(BaseAddress + 0x90))				   // MMFLOAT sin(MMFLOAT)
#define Vector_DrawCircle (*(unsigned int *)(BaseAddress + 0x94))		   // DrawCircle(int x, int y, int radius, int w, int c, int fill, MMFLOAT aspect)
#define Vector_DrawTriangle (*(unsigned int *)(BaseAddress + 0x98))		   // DrawTriangle(int x0, int y0, int x1, int y1, int x2, int y2, int c, int fill)
#define Vector_Timer (*(unsigned int *)(BaseAddress + 0x9C))			   // uint64_t timer(void)
#define Vector_FMul (*(unsigned int *)(BaseAddress + 0xA0))				   // MMFLOAT FMul(MMFLOAT a, MMFLOAT b){ return a * b; }
#define Vector_FAdd (*(unsigned int *)(BaseAddress + 0xA4))				   // MMFLOAT FAdd(MMFLOAT a, MMFLOAT b){ return a + b; }
#define Vector_FSub (*(unsigned int *)(BaseAddress + 0xA8))				   // MMFLOAT FSub(MMFLOAT a, MMFLOAT b){ return a - b; }
#define Vector_FDiv (*(unsigned int *)(BaseAddress + 0xAC))				   // MMFLOAT FDiv(MMFLOAT a, MMFLOAT b){ return a / b; }
#define Vector_FCmp (*(unsigned int *)(BaseAddress + 0xB0))				   // int   FCmp(MMFLOAT a,MMFLOAT b){if(a>b) return 1;else if(a<b)return -1; else return 0;}
#define Vector_LoadFloat (*(unsigned int *)(BaseAddress + 0xB4))		   /* MMFLOAT LoadFloat(unsigned long long C)){union ftype{ unsigned long long a; MMFLOAT b;}f;f.a=c;return f.b; }*/
#define Vector_CFuncInt1 *(unsigned int *)(BaseAddress + 0xB8)			   // CFuncInt1
#define Vector_CFuncInt2 *(unsigned int *)(BaseAddress + 0xBC)			   // CFuncInt2
#define Vector_CSubComplete (*(unsigned int *)(BaseAddress + 0xC0))		   // CSubComplete
#define Vector_AudioOutput *(unsigned int *)(BaseAddress + 0xC4)		   // AudioOutput(int left, int right)
#define Vector_IDiv (*(unsigned int *)(BaseAddress + 0xC8))				   // int IDiv(int a, int b){ return a / b; }
#define Vector_AUDIO_WRAP (*(volatile unsigned int *)(BaseAddress + 0xCC)) // AUDIO_WRAP
#define Vector_CFuncInt3 *(unsigned int *)(BaseAddress + 0xD0)			   // CFuncInt3
#define Vector_CFuncInt4 *(unsigned int *)(BaseAddress + 0xD4)			   // CFuncInt4
#define Vector_PIOExecute (*(unsigned int *)(BaseAddress + 0xD8))		   // void PioExecute(int pio, int sm, uint32_t instruction)
// --- appended slots (firmware >= the build that added framebuffer access) ---
#define Vector_WriteBuf (*(unsigned int *)(BaseAddress + 0xDC))		   // unsigned char *WriteBuf   (current write framebuffer)
#define Vector_FrameBuf (*(unsigned int *)(BaseAddress + 0xE0))		   // unsigned char *FrameBuf
#define Vector_LayerBuf (*(unsigned int *)(BaseAddress + 0xE4))		   // unsigned char *LayerBuf
#define Vector_DisplayBuf (*(unsigned int *)(BaseAddress + 0xE8))	   // unsigned char *DisplayBuf
#define Vector_DrawPixel (*(unsigned int *)(BaseAddress + 0xEC))	   // void (*DrawPixel)(int x,int y,int c)
#define Vector_Display_Refresh (*(unsigned int *)(BaseAddress + 0xF0)) // void Display_Refresh(void)
#define Vector_Cosine (*(unsigned int *)(BaseAddress + 0xF4))		   // MMFLOAT cos(MMFLOAT)
#define Vector_Sqrt (*(unsigned int *)(BaseAddress + 0xF8))			   // MMFLOAT sqrt(MMFLOAT)
#define Vector_Atan2 (*(unsigned int *)(BaseAddress + 0xFC))		   // MMFLOAT atan2(MMFLOAT,MMFLOAT)
#define Vector_Power (*(unsigned int *)(BaseAddress + 0x100))		   // MMFLOAT pow(MMFLOAT,MMFLOAT)
// --- single-precision (float) routines (faster software float than double) ---
#define Vector_SAdd (*(unsigned int *)(BaseAddress + 0x104))   // float SAdd(float,float)
#define Vector_SSub (*(unsigned int *)(BaseAddress + 0x108))   // float SSub(float,float)
#define Vector_SMul (*(unsigned int *)(BaseAddress + 0x10C))   // float SMul(float,float)
#define Vector_SDiv (*(unsigned int *)(BaseAddress + 0x110))   // float SDiv(float,float)
#define Vector_SCmp (*(unsigned int *)(BaseAddress + 0x114))   // int   SCmp(float,float)
#define Vector_SSin (*(unsigned int *)(BaseAddress + 0x118))   // float sinf(float)
#define Vector_SCos (*(unsigned int *)(BaseAddress + 0x11C))   // float cosf(float)
#define Vector_SSqrt (*(unsigned int *)(BaseAddress + 0x120))  // float sqrtf(float)
#define Vector_SAtan2 (*(unsigned int *)(BaseAddress + 0x124)) // float atan2f(float,float)
#define Vector_SPow (*(unsigned int *)(BaseAddress + 0x128))   // float powf(float,float)
#define Vector_DtoS (*(unsigned int *)(BaseAddress + 0x12C))   // float DtoS(double)     double->single
#define Vector_StoD (*(unsigned int *)(BaseAddress + 0x130))   // double StoD(float)     single->double
#define Vector_StoI (*(unsigned int *)(BaseAddress + 0x134))   // long long StoI(float)  single->int (rounds)
#define Vector_ItoS (*(unsigned int *)(BaseAddress + 0x138))   // float ItoS(long long)  int->single
#define Vector_IMod (*(unsigned int *)(BaseAddress + 0x13C))   // int IMod(int a, int b){ return a % b; }
// 64-bit integer helpers. A CSUB links without libgcc, and on Cortex-M0+ these
// are the only long long operations GCC cannot emit inline - add, subtract,
// negate, compare, AND/OR/XOR and shifts by a CONSTANT all compile to inline
// code and need no vector.
#define Vector_LMul (*(unsigned int *)(BaseAddress + 0x140)) // long long LMul(long long,long long)   a * b
#define Vector_LDiv (*(unsigned int *)(BaseAddress + 0x144)) // long long LDiv(long long,long long)   a / b
#define Vector_LMod (*(unsigned int *)(BaseAddress + 0x148)) // long long LMod(long long,long long)   a % b
#define Vector_LShl (*(unsigned int *)(BaseAddress + 0x14C)) // long long LShl(long long,int)         a << n
#define Vector_LAsr (*(unsigned int *)(BaseAddress + 0x150)) // long long LAsr(long long,int)         a >> n (signed)
#define Vector_LLsr (*(unsigned int *)(BaseAddress + 0x154)) // unsigned long long LLsr(unsigned long long,int)
// block moves
#define Vector_memcpy (*(unsigned int *)(BaseAddress + 0x158))  // void *memcpy(void*,const void*,size_t)
#define Vector_memset (*(unsigned int *)(BaseAddress + 0x15C))  // void *memset(void*,int,size_t)
#define Vector_memmove (*(unsigned int *)(BaseAddress + 0x160)) // void *memmove(void*,const void*,size_t)
// MMBasic string primitives. An MMBasic string is a LENGTH BYTE followed by the
// data - not a C string - so these are the conversions and the three operations
// that length-prefixed form needs. They are the firmware's own routines, not
// copies, so a CSUB and the interpreter always agree.
#define Vector_MtoC (*(unsigned int *)(BaseAddress + 0x164))    // unsigned char *MtoC(unsigned char *)
#define Vector_CtoM (*(unsigned int *)(BaseAddress + 0x168))    // unsigned char *CtoM(unsigned char *)
#define Vector_Mstrcpy (*(unsigned int *)(BaseAddress + 0x16C)) // void Mstrcpy(unsigned char *dst, unsigned char *src)
#define Vector_Mstrcat (*(unsigned int *)(BaseAddress + 0x170)) // void Mstrcat(unsigned char *dst, const unsigned char *src)
#define Vector_Mstrcmp (*(unsigned int *)(BaseAddress + 0x174)) // int Mstrcmp(const unsigned char *, const unsigned char *)
// MMBasic string OPERATIONS. These are the bodies of LEFT$, RIGHT$, UCASE$/
// LCASE$, MID$, CHR$ and SPACE$/STRING$ with the argument parsing left behind
// in the interpreter, so a CSUB runs exactly the code MMBasic runs. Each takes
// the destination as its first argument - GetTempStrMemory() (0x30) gives a
// STRINGSIZE buffer the interpreter reclaims after the CSUB returns - and each
// returns that destination, so they nest.
#define Vector_StrLeft (*(unsigned int *)(BaseAddress + 0x178))  // LEFT$
#define Vector_StrRight (*(unsigned int *)(BaseAddress + 0x17C)) // RIGHT$
#define Vector_StrCase (*(unsigned int *)(BaseAddress + 0x180))  // UCASE$ / LCASE$
#define Vector_StrMid (*(unsigned int *)(BaseAddress + 0x184))   // MID$
#define Vector_StrChar (*(unsigned int *)(BaseAddress + 0x188))  // CHR$
#define Vector_StrFill (*(unsigned int *)(BaseAddress + 0x18C))  // SPACE$ / STRING$
#define Vector_StrInstr (*(unsigned int *)(BaseAddress + 0x190))  // INSTR
#define Vector_StrFormat (*(unsigned int *)(BaseAddress + 0x194)) // STR$
#define Vector_TimerVal (*(unsigned int *)(BaseAddress + 0x198))  // TIMER, milliseconds
#define Vector_RndVal (*(unsigned int *)(BaseAddress + 0x19C))    // RND
#define Vector_Log (*(unsigned int *)(BaseAddress + 0x1A0))       // MMFLOAT log(MMFLOAT)
#define Vector_Tan (*(unsigned int *)(BaseAddress + 0x1A4))       // MMFLOAT tan(MMFLOAT)
#define Vector_StrVal (*(unsigned int *)(BaseAddress + 0x1A8))    // VAL, on a C string
#define Vector_TimerSet (*(unsigned int *)(BaseAddress + 0x1AC))  // TIMER = n
// The colours COLOUR set. These slots hold the ADDRESS of the variable, as
// HRes and VRes do, so the macro below reads its value at the point of use.
#define Vector_gui_fcolour (*(unsigned int *)(BaseAddress + 0x1B0))
#define Vector_gui_bcolour (*(unsigned int *)(BaseAddress + 0x1B4))
// PIN(n) and PIN(n) = v, with MMBasic's own mode dispatch behind them - a digital
// level, a raw ADC count, a filtered voltage or a frequency, whatever SETPIN made
// the pin. Neither can raise an error - it would longjmp out of the CSUB - so an
// invalid or non-input pin reads 0, and a write to anything that is not DOUT, CIN
// or unconfigured does nothing. Branch on ExtCurrentConfig[] if that matters.
#define Vector_PinVal (*(unsigned int *)(BaseAddress + 0x1B8))
#define Vector_PinPut (*(unsigned int *)(BaseAddress + 0x1BC))
// RP2040/RP2350 common, non-resetting functions; append-only CallTable slots.
#define Vector_MMInkey (*(unsigned int *)(BaseAddress + 0x1C0))         // int MMInkey(void)
#define Vector_kbhitConsole (*(unsigned int *)(BaseAddress + 0x1C4))   // int kbhitConsole(void)
#define Vector_DrawRBox (*(unsigned int *)(BaseAddress + 0x1C8))       // void DrawRBox(x1,y1,x2,y2,r,c,fill)
#define Vector_BasicCallTyped (*(unsigned int *)(BaseAddress + 0x1CC)) // VM typed SUB/FUNCTION callback
#define Vector_PCMPlay (*(unsigned int *)(BaseAddress + 0x1D0))
#define Vector_PCMStart (*(unsigned int *)(BaseAddress + 0x1D4))
#define Vector_PCMStop (*(unsigned int *)(BaseAddress + 0x1D8))
#define Vector_PCMPlaying (*(unsigned int *)(BaseAddress + 0x1DC))
#define Vector_PCMPoll (*(unsigned int *)(BaseAddress + 0x1E0))

/* Native BASIC callbacks are available to classical externally compiled CSUBs
   via CallTable, using the same value ABI as the firmware TinyCC API v10.
   TCC programs use <picomite/basic.h> and its normal symbol exports. */
#ifdef __PM_FIRMWARE__
#include <picomite/basic.h>
#endif
#ifndef PM_BASIC_VALUE_DEFINED
#define PM_BASIC_VALUE_DEFINED
#define PM_BASIC_INTEGER 1
#define PM_BASIC_FLOAT   2
#define PM_BASIC_STRING  3
typedef struct {
    int type;
    long long integer;
    double number;
    const char *string;
} pm_basic_value;
#endif
#ifndef __PM_FIRMWARE__
static inline void pm_basic_sub(const char *name, const pm_basic_value *args, unsigned count)
{
    ((void (*)(int, const char *, const pm_basic_value *, unsigned,
               pm_basic_value *, char *, unsigned))Vector_BasicCallTyped)(
        0, name, args, count, (pm_basic_value *)0, (char *)0, 0);
}
static inline void pm_basic_function(const char *name, const pm_basic_value *args,
                                     unsigned count, pm_basic_value *result,
                                     char *strbuf, unsigned capacity)
{
    ((void (*)(int, const char *, const pm_basic_value *, unsigned,
               pm_basic_value *, char *, unsigned))Vector_BasicCallTyped)(
        1, name, args, count, result, strbuf, capacity);
}
#endif

/* Native PCM API for both RP2040/RP2350 CSUBs; no IRQ callbacks. */
#ifndef PM_PCM_CALLBACK_DEFINED
#define PM_PCM_CALLBACK_DEFINED
typedef unsigned (*pm_pcm_callback)(int16_t *dst, unsigned capacity_frames, void *userdata);
#endif
#ifdef __PM_FIRMWARE__
#include <picomite/audio.h> /* use TinyCC symbol exports, not CallTable shims */
#else
static inline void pm_pcm_play(const int16_t *samples, unsigned frames, unsigned rate, unsigned channels)
{
    ((void (*)(const int16_t *, unsigned, unsigned, unsigned))Vector_PCMPlay)(samples, frames, rate, channels);
}
static inline void pm_pcm_start(unsigned rate, unsigned channels, pm_pcm_callback fill, void *userdata)
{
    ((void (*)(unsigned, unsigned, pm_pcm_callback, void *))Vector_PCMStart)(rate, channels, fill, userdata);
}
static inline void pm_pcm_stop(void) { ((void (*)(void))Vector_PCMStop)(); }
static inline int pm_pcm_playing(void) { return ((int (*)(void))Vector_PCMPlaying)(); }
static inline void pm_pcm_poll(void) { ((void (*)(void))Vector_PCMPoll)(); }
#endif
#define Vector_CSubYield (*(unsigned int *)(BaseAddress + 0x1E4)) // THREAD YIELD (V8.00.00b5 on)

// Macros to call each function.
#define uSec(a) ((void (*)(unsigned long long))Vector_uSec)(a)
#define putConsole(a, b) ((void (*)(int, int))Vector_putConsole)(a, b)
#define getConsole() ((int (*)(void))Vector_getConsole)()
// INKEY$ decoder: consumes one key and returns -1 when none is waiting.
#define MMInkey() ((int (*)(void))Vector_MMInkey)()
// Raw console queue length (does not include MMInkey's decoded/pushback keys).
#define kbhitConsole() ((int (*)(void))Vector_kbhitConsole)()
#define ExtCfg(a, b, c) ((void (*)(int, int, int))Vector_ExtCfg)(a, b, c)
#define ExtSet(a, b) ((void (*)(int, int))Vector_ExtSet)(a, b)
#define ExtInp(a) ((int (*)(int))Vector_ExtInp)(a)
#define PinSetBit(a, b) ((void (*)(int, int))Vector_PinSetBit)(a, b)
#define PinRead(a) ((int (*)(int))Vector_PinRead)(a)
#define MMPrintString(a) ((void (*)(char *))Vector_MMPrintString)(a)
#define IntToStr(a, b, c) ((void (*)(char *, long long int, unsigned int))Vector_IntToStr)(a, b, c)
#define CheckAbort() ((void (*)(void))Vector_CheckAbort)()
#define GetMemory(a) ((void *(*)(int))Vector_GetMemory)(a)
#define GetTempMemory(a) ((void *(*)(int))Vector_GetTempMemory)(a)
#define FreeMemory(a) ((void (*)(void *))Vector_FreeMemory)(a)
#define DrawRectangle(a, b, c, d, e) ((void (*)(int, int, int, int, int))(*(unsigned int *)Vector_DrawRectangle))(a, b, c, d, e)
#define DrawRectangleVector (*(unsigned int *)Vector_DrawRectangle)
// DrawPixel(x,y,rgb): the firmware's per-mode pixel writer. Pass a FULL RGB
// colour; it packs for the active format (RGB121/RGB332/RGB565/...), so this is
// format- and version-independent - the safe way to plot from a CSUB.
#define DrawPixel(a, b, c) ((void (*)(int, int, int))(*(unsigned int *)Vector_DrawPixel))(a, b, c)
#define DrawBitmap(a, b, c, d, e, f, g, h) ((void (*)(int, int, int, int, int, int, int, char *))(*(unsigned int *)Vector_DrawBitmap))(a, b, c, d, e, f, g, h)
#define DrawBitmapVector (*(unsigned int *)Vector_DrawBitmap)
#define DrawLine(a, b, c, d, e, f) ((void (*)(int, int, int, int, int, int))Vector_DrawLine)(a, b, c, d, e, f)
#define FontTable (void *)((int *)(Vector_FontTable))
#define ExtCurrentConfig ((volatile int *)Vector_ExtCurrentConfig)
#define HRes (*(short *)Vector_HRes) // (short in the firmware, as VRes: an int read takes in the variable after it)
#define gui_fcolour (*(int *)Vector_gui_fcolour)
#define gui_bcolour (*(int *)Vector_gui_bcolour)
#define PinVal(a) ((MMFLOAT(*)(int))Vector_PinVal)(a)
#define PinPut(a, b) ((void (*)(int, int))Vector_PinPut)(a, b)
#define CSubYield() ((void (*)(void))Vector_CSubYield)()
#define VRes (*(short *)Vector_VRes)
#define SoftReset(SOFT_RESET) ((void (*)(void))Vector_SoftReset)()
#define error(a) ((void (*)(char *))Vector_error)(a)
#define ProgFlash ((int *)Vector_ProgFlash)
#define g_slotrec ((struct s_vartbl **)Vector_slotrec)
#define g_varcnt (*(unsigned int *)Vector_varcnt)
#define DrawBuffer(a, b, c, d, e) ((void (*)(int, int, int, int, char *))(*(unsigned int *)Vector_DrawBuffer))(a, b, c, d, e)
#define DrawBufferVector (*(unsigned int *)Vector_DrawBuffer)
#define ReadBuffer(a, b, c, d, e) ((void (*)(int, int, int, int, char *))(*(unsigned int *)Vector_ReadBuffer))(a, b, c, d, e)
#define ReadBufferVector (*(unsigned int *)Vector_ReadBuffer)
#define FloatToStr(a, b, c, d, e) ((void (*)(char *, MMFLOAT, int, int, char))Vector_FloatToStr)(a, b, c, d, e)
// NOTE:  The argument to RunBasicSub is a string specifying the name of the BASIC subroutine to be executed.
//        It MUST be terminated with TWO null chars.
#define RunBasicSub(a) ((void (*)(char *))Vector_ExecuteProgram)(a)
#define CFuncmSec (*(unsigned int *)Vector_CFuncmSec)
#define CFuncRam ((int *)Vector_CFuncRam)
#define ScrollLCD(a, b) ((void (*)(int, int))(*(unsigned int *)Vector_ScrollLCD))(a, b)
#define ScrollLCDVector (*(unsigned int *)Vector_ScrollLCD)
// --- Removed: the wrappers below had NO matching slot in PicoMite's CallTable[]
//     (carried over from the Micromite/CMM2 ports). They referenced undefined
//     Vector_* names and would fail to compile if used. If any are ever added to
//     CallTable[] in PicoMite.c, define the Vector_* offset above and restore the
//     wrapper here:
//       ScrollBufferV, ScrollBufferH, DrawBufferFast, ReadBufferFast,
//       MoveBufferFast, RoutineChecks, GetPageAddress, ReadPageAddress,
//       WritePageAddress, FastTimer, TicksPerUsec, map, VideoColour
//       (and their ...Vector aliases)
#define IntToFloat(a) ((MMFLOAT (*)(long long))Vector_IntToFloat)(a)
#define FloatToInt(a) ((long long (*)(MMFLOAT))Vector_FloatToInt)(a)
#define Option (*(struct option_s *)(unsigned int)Vector_Option)
#define uSecTimer ((unsigned long long (*)(void))Vector_Timer)
#define Sine(a) ((MMFLOAT (*)(MMFLOAT))Vector_Sine)(a)
#define DrawCircle(a, b, c, d, e, f, g) ((void (*)(int, int, int, int, int, int, MMFLOAT))Vector_DrawCircle)(a, b, c, d, e, f, g)
// RBOX: coordinates are both inclusive, unlike the BASIC width/height syntax.
#define DrawRBox(x1, y1, x2, y2, radius, colour, fill) \
    ((void (*)(int, int, int, int, int, int, int))Vector_DrawRBox)(x1, y1, x2, y2, radius, colour, fill)
#define DrawTriangle(a, b, c, d, e, f, g, h) ((void (*)(int, int, int, int, int, int, int, int))Vector_DrawTriangle)(a, b, c, d, e, f, g, h)
#define LoadFloat(a) ((MMFLOAT (*)(unsigned int))Vector_LoadFloat)(a)
#define FMul(a, b) ((MMFLOAT (*)(MMFLOAT, MMFLOAT))Vector_FMul)(a, b)
#define FAdd(a, b) ((MMFLOAT (*)(MMFLOAT, MMFLOAT))Vector_FAdd)(a, b)
#define FSub(a, b) ((MMFLOAT (*)(MMFLOAT, MMFLOAT))Vector_FSub)(a, b)
#define FDiv(a, b) ((MMFLOAT (*)(MMFLOAT, MMFLOAT))Vector_FDiv)(a, b)
#define FCmp(a, b) ((int (*)(MMFLOAT, MMFLOAT))Vector_FCmp)(a, b)
#define CFuncInt1 (*(unsigned int *)Vector_CFuncInt1)
#define CFuncInt2 (*(unsigned int *)Vector_CFuncInt2)
// #define Interrupt                       (*(unsigned int *) Vector_CSubComplete)
#define Interrupt (*(char *)Vector_CSubComplete) // CSubComplete now char in 5.08.00
#define AudioOutputVector (*(unsigned int *)Vector_AudioOutput)
#define AudioOutput(a, b) ((void (*)(uint16_t, uint16_t))(*(unsigned int *)Vector_AudioOutput))(a, b)
#define IDiv(a, b) ((int (*)(int, int))Vector_IDiv)(a, b)
#define AUDIO_WRAP (*(uint16_t *)Vector_AUDIO_WRAP)
#define CFuncInt3 (*(unsigned int *)Vector_CFuncInt3)
#define CFuncInt4 (*(unsigned int *)Vector_CFuncInt4)
#define PIOExecute(a, b, c) ((void (*)(int, int, unsigned int))Vector_PIOExecute)(a, b, c)
// --- appended wrappers ---
// Framebuffer pointers: each reads the CURRENT pointer value (WriteBuf follows
// FRAMEBUFFER WRITE). The BYTES are mode-specific (e.g. RGB121 = 4bpp/2-px-per-
// byte, RGB332 = 1 byte/px), so raw access assumes you know your screen mode.
// For format-/version-independent plotting use DrawPixel(x,y,rgb) instead.
#define WriteBuf (*(unsigned char **)Vector_WriteBuf)
#define FrameBuf (*(unsigned char **)Vector_FrameBuf)
#define LayerBuf (*(unsigned char **)Vector_LayerBuf)
#define DisplayBuf (*(unsigned char **)Vector_DisplayBuf)
#define Display_Refresh() ((void (*)(void))Vector_Display_Refresh)()
#define Cosine(a) ((MMFLOAT (*)(MMFLOAT))Vector_Cosine)(a)
#define Sqrt(a) ((MMFLOAT (*)(MMFLOAT))Vector_Sqrt)(a)
#define Atan2(a, b) ((MMFLOAT (*)(MMFLOAT, MMFLOAT))Vector_Atan2)(a, b)
#define Power(a, b) ((MMFLOAT (*)(MMFLOAT, MMFLOAT))Vector_Power)(a, b)
// single-precision (float) wrappers
#define SAdd(a, b) ((float (*)(float, float))Vector_SAdd)(a, b)
#define SSub(a, b) ((float (*)(float, float))Vector_SSub)(a, b)
#define SMul(a, b) ((float (*)(float, float))Vector_SMul)(a, b)
#define SDiv(a, b) ((float (*)(float, float))Vector_SDiv)(a, b)
#define SCmp(a, b) ((int (*)(float, float))Vector_SCmp)(a, b)
#define SSin(a) ((float (*)(float))Vector_SSin)(a)
#define SCos(a) ((float (*)(float))Vector_SCos)(a)
#define SSqrt(a) ((float (*)(float))Vector_SSqrt)(a)
#define SAtan2(a, b) ((float (*)(float, float))Vector_SAtan2)(a, b)
#define SPow(a, b) ((float (*)(float, float))Vector_SPow)(a, b)
#define DtoS(a) ((float (*)(double))Vector_DtoS)(a)
#define StoD(a) ((double (*)(float))Vector_StoD)(a)
#define StoI(a) ((long long (*)(float))Vector_StoI)(a)
#define ItoS(a) ((float (*)(long long))Vector_ItoS)(a)
#define IMod(a, b) ((int (*)(int, int))Vector_IMod)(a, b)
#define LMul(a, b) ((long long (*)(long long, long long))Vector_LMul)(a, b)
#define LDiv(a, b) ((long long (*)(long long, long long))Vector_LDiv)(a, b)
#define LMod(a, b) ((long long (*)(long long, long long))Vector_LMod)(a, b)
#define LShl(a, b) ((long long (*)(long long, int))Vector_LShl)(a, b)
#define LAsr(a, b) ((long long (*)(long long, int))Vector_LAsr)(a, b)
#define LLsr(a, b) ((unsigned long long (*)(unsigned long long, int))Vector_LLsr)(a, b)

/* MMBasic strings. The format is a length byte followed by the data, so a
   string handed to a CSUB is NOT a C string: s[0] is its length and s+1 is the
   first character. MtoC and CtoM convert IN PLACE and return the buffer, so
   MtoC(s) makes s usable with C string functions and CtoM(s) puts it back.
   The destination of Mstrcpy/Mstrcat must have room - a simple MMBasic string
   variable always has STRINGSIZE (256) bytes, but an array DIMmed with LENGTH
   has only what was asked for. */
#define MtoC(a) ((unsigned char *(*)(unsigned char *))Vector_MtoC)(a)
#define CtoM(a) ((unsigned char *(*)(unsigned char *))Vector_CtoM)(a)
#define Mstrcpy(a, b) ((void (*)(unsigned char *, unsigned char *))Vector_Mstrcpy)(a, b)
#define Mstrcat(a, b) ((void (*)(unsigned char *, const unsigned char *))Vector_Mstrcat)(a, b)
#define Mstrcmp(a, b) ((int (*)(const unsigned char *, const unsigned char *))Vector_Mstrcmp)(a, b)
#define StrLeft(d, s, n) ((unsigned char *(*)(unsigned char *, const unsigned char *, int))Vector_StrLeft)(d, s, n)
#define StrRight(d, s, n) ((unsigned char *(*)(unsigned char *, const unsigned char *, int))Vector_StrRight)(d, s, n)
#define StrCase(d, s, up) ((unsigned char *(*)(unsigned char *, const unsigned char *, int))Vector_StrCase)(d, s, up)
#define StrMid(d, s, p, n) ((unsigned char *(*)(unsigned char *, const unsigned char *, int, int))Vector_StrMid)(d, s, p, n)
#define StrChar(d, c) ((unsigned char *(*)(unsigned char *, int))Vector_StrChar)(d, c)
#define StrFill(d, c, n) ((unsigned char *(*)(unsigned char *, int, int))Vector_StrFill)(d, c, n)
#define StrInstr(a, b, st) ((int (*)(const unsigned char *, const unsigned char *, int))Vector_StrInstr)(a, b, st)
#define StrFormat(d, f, i, isint, m, n, c) ((unsigned char *(*)(unsigned char *, MMFLOAT, long long, int, int, int, int))Vector_StrFormat)(d, f, i, isint, m, n, c)
#define TimerVal() ((MMFLOAT (*)(void))Vector_TimerVal)()
#define RndVal() ((MMFLOAT (*)(void))Vector_RndVal)()
#define Log(a) ((MMFLOAT (*)(MMFLOAT))Vector_Log)(a)
#define Tan(a) ((MMFLOAT (*)(MMFLOAT))Vector_Tan)(a)
// StrVal wants a C string, not an MMBasic one - MtoC a copy first. It returns
// non-zero when the answer is a float (in *f) and zero when it is an integer.
#define StrVal(p, f, i) ((int (*)(const unsigned char *, MMFLOAT *, long long *))Vector_StrVal)(p, f, i)
#define TimerSet(ms) ((void (*)(long long))Vector_TimerSet)(ms)

/* memcpy / memset / memmove shims.
 *
 * These three are different from every other entry above: the compiler emits
 * calls to them BY NAME, without you writing one - a `char buf[64] = {0}`, a
 * struct assignment or an array copy all become a call to memset/memcpy. A
 * macro cannot catch those, so the SYMBOLS have to exist in the blob. Define
 * CSUB_MEM_SHIMS before including this header and these forward to the
 * firmware's own routines through the CallTable (about eight instructions
 * each); leave it undefined and you save the space, at the price of a link
 * error if the compiler wants one.
 *
 * (The bodies cannot recurse: they are indirect calls through a vector, not
 * loops the compiler could turn back into a memcpy.)
 */
#ifdef CSUB_MEM_SHIMS
void *memcpy(void *d, const void *s, size_t n) { return ((void *(*)(void *, const void *, size_t))Vector_memcpy)(d, s, n); }
void *memset(void *d, int c, size_t n) { return ((void *(*)(void *, int, size_t))Vector_memset)(d, c, n); }
void *memmove(void *d, const void *s, size_t n) { return ((void *(*)(void *, const void *, size_t))Vector_memmove)(d, s, n); }
#endif

// a variable's record.  g_slotrec[i] points at variable i's (MAXVARS of them: the locals first, then
// the globals, hashed); a free or erased global's slot points at a record whose type is 0 or T_BLOCKED.
// A global's record is in the heap and stays where it is while the variable exists.
struct s_vartbl
{						  // structure of the variable table
	char name[MAXVARLEN]; // variable's name
	char type;			  // its type (T_NUM, T_INT or T_STR)
	char level;			  // its subroutine or function level (used to track local variables)
	unsigned char size;	  // the number of chars to allocate for each element in a string array
	/* The firmware calls these namelen and dimtbl; retain dummy/dims as
	   source-compatible aliases for externally compiled CSUBs. */
	union { unsigned char namelen; char dummy; };
#ifdef PICORP2350
	union {
		int __attribute__((aligned(4))) dimtbl[MAXDIM];
		int __attribute__((aligned(4))) dims[MAXDIM];
	};
#else
	union {
		short __attribute__((aligned(4))) dimtbl[MAXDIM];
		short __attribute__((aligned(4))) dims[MAXDIM];
	};
#endif
	union u_val
	{
		MMFLOAT f;		   // the value if it is a float
		long long int i;   // the value if it is an integer
		MMFLOAT *fa;	   // pointer to the allocated memory if it is an array of floats
		long long int *ia; // pointer to the allocated memory if it is an array of integers
		char *s;		   // pointer to the allocated memory if it is a string
	} __attribute__((aligned(8))) val;
} __attribute__((aligned(8)));

//  Useful macros

// Physical dimension entry -2 represents the upper bound zero under OPTION BASE 0.
// Entries are DECLARED UPPER BOUNDS, not array element counts.
#define CSUB_DIM_ONE (-2)

// Types used to define a variable in its record (the type field).   Often they are ORed together.
// Also used in tokens and arguments to functions
#define T_NOTYPE 0	   // type not set or discovered
#define T_NBR 0x01	   // number (or float) type
#define T_STR 0x02	   // string type
#define T_INT 0x04	   // 64 bit integer type
#define T_PTR 0x08	   // the variable points to another variable's data
#define T_IMPLIED 0x10 // the variables type does not have to be specified with a suffix
#define T_CONST 0x20   // the contents of this variable cannot be changed
#define T_BLOCKED 0x40 // Hash table entry blocked after ERASE

//***************************************************************************************************
// Constants and definitions copied from the Micromite MkII and Micromite Plus source
//***************************************************************************************************

// The Option structure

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
	uint8_t audio_bluetooth; // OPTION AUDIO BLUETOOTH (formerly spare)
#else
	char spare;
#endif
	int CPU_Speed;
	unsigned int Telnet; // Also stores size of program flash (start of LIBRARY code)

	/* Color settings */
	int DefaultFC, DefaultBC; // Default colors
	short version;			  // 40 bytes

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
	uint8_t BACKLIGHT_KBD;			 // *EB*
	uint8_t BACKLIGHT_LCD;			 // *EB*
	uint16_t D4;					 // *EB*
	unsigned int GPSBaud;			 // *EB*
	unsigned char pins[8];			 // General use storage for CFunctions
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
	uint8_t Compile; // OPTION COMPILE (RP2350), from the front of extensions[] (V7)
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
	uint8_t Radio; // PC3 OPTION RADIO: reclaim one byte from extensions[]
	unsigned char extensions[56];
#else
	unsigned char extensions[57];
#endif
#else
	unsigned char extensions[65]; // preserve the 896-byte options layout
#endif
	uint8_t PrintScreenFormat; // PNG (1) or BMP (other)
	uint8_t CYW43_ON, CYW43_D, CYW43_CS, CYW43_CLK; // OPTION CYW43 PINS
	uint32_t LIBRARY_HASH; // final 4 bytes, offset 892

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
/* The live firmware stores the options in exactly 7 XMODEM blocks (plus
   the BLE TLV when present); expose layout errors at CSUB compile time. */
typedef char PicoCFunctions_OptionsHashOffset[(offsetof(struct option_s, LIBRARY_HASH) == 892) ? 1 : -1];
#if defined(PICOMITEBT) || defined(PICOMITEBTH) || defined(PICOMITEHDMIBTH)
typedef char PicoCFunctions_OptionsSize[(sizeof(struct option_s) == 896 + 2048) ? 1 : -1];
#else
typedef char PicoCFunctions_OptionsSize[(sizeof(struct option_s) == 896) ? 1 : -1];
#endif

// Define the offsets from the PORT address
// these are used by GetPortAddr(a,b)
#define ANSEL -8
#define ANSELCLR -7
#define ANSELSET -6
#define ANSELINV -5
#define TRIS -4
#define TRISCLR -3
#define TRISSET -2
#define TRISINV -1
#define PORT 0
#define PORTCLR 1
#define PORTSET 2
#define PORTINV 3
#define LAT 4
#define LATCLR 5
#define LATSET 6
#define LATINV 7
#define ODC 8
#define ODCCLR 9
#define ODCSET 10
#define ODCINV 11
#define CNPU 12
#define CNPUCLR 13
#define CNPUSET 14
#define CNPUINV 15
#define CNPD 16
#define CNPDCLR 17
#define CNPDSET 18
#define CNPDINV 19
#define CNCON 20
#define CNCONCLR 21
#define CNCONSET 22
#define CNCONINV 23
#define CNEN 24
#define CNENCLR 25
#define CNENSET 26
#define CNENINV 27
#define CNSTAT 28
#define CNSTATCLR 29
#define CNSTATSET 30
#define CNSTATINV 31

// configurations for an I/O pin
// these are used by ExtCfg(a,b,c)
#define EXT_NOT_CONFIG 0
#define EXT_ANA_IN 1
#define EXT_DIG_IN 2
#define EXT_FREQ_IN 3
#define EXT_PER_IN 4
#define EXT_CNT_IN 5
#define EXT_INT_HI 6
#define EXT_INT_LO 7
#define EXT_DIG_OUT 8
#define EXT_HEARTBEAT 9
#define EXT_INT_BOTH 10
#define EXT_UART0TX 11
#define EXT_UART0RX 12
#define EXT_UART1TX 13
#define EXT_UART1RX 14
#define EXT_I2C0SDA 15
#define EXT_I2C0SCL 16
#define EXT_I2C1SDA 17
#define EXT_I2C1SCL 18
#define EXT_SPI0RX 19
#define EXT_SPI0TX 20
#define EXT_SPI0SCK 21
#define EXT_SPI1RX 22
#define EXT_SPI1TX 23
#define EXT_SPI1SCK 24
#define EXT_IR 25
#define EXT_INT1 26
#define EXT_INT2 27
#define EXT_INT3 28
#define EXT_INT4 29
#define EXT_PWM0A 30
#define EXT_PWM0B 31
#define EXT_PWM1A 32
#define EXT_PWM1B 33
#define EXT_PWM2A 34
#define EXT_PWM2B 35
#define EXT_PWM3A 36
#define EXT_PWM3B 37
#define EXT_PWM4A 38
#define EXT_PWM4B 39
#define EXT_PWM5A 40
#define EXT_PWM5B 41
#define EXT_PWM6A 42
#define EXT_PWM6B 43
#define EXT_PWM7A 44
#define EXT_PWM7B 45
#define EXT_PIO0_OUT 46
#define EXT_PIO1_OUT 47
#define EXT_DS18B20_RESERVED 0x100 // this pin is reserved for DS18B20 and cannot be used
#define EXT_COM_RESERVED 0x200	   // this pin is reserved and SETPIN and PIN cannot be used
#define EXT_BOOT_RESERVED 0x400	   // this pin is reserved at bootup and cannot be used
#ifdef __TINYC__
#define NOP() ((void)0) /* TinyCC has no ARM inline assembler */
#else
#define NOP() __asm volatile("nop")
#endif
#define USERLCDPANEL 25