/*
 * @cond
 * The following section will be excluded from the documentation.
 */
/* *********************************************************************************************************************
PicoMite MMBasic

MMBasic.h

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

#ifndef __MMBASIC_H
#define __MMBASIC_H

#ifdef __cplusplus
extern "C"
{
#endif

/* Standard includes */
#include <stdlib.h>
#include <setjmp.h>
#include <string.h>
#include <ctype.h>
#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stdbool.h>

/* Hardware family detection */
#if defined(MAXIMITE) || defined(UBW32) || defined(DUINOMITE) || defined(COLOUR)
#define MMFAMILY
#endif

#include "configuration.h"

/* ============================================================================
 * Type definitions for data items
 * Used in tokens, variables and arguments to functions
 * ============================================================================ */
#define T_NOTYPE 0x00  // type not set or discovered
#define T_NBR 0x01     // number (or float) type
#define T_STR 0x02     // string type
#define T_INT 0x04     // 64 bit integer type
#define T_PTR 0x08     // the variable points to another variable's data
#define T_IMPLIED 0x10 // the variables type does not have to be specified with a suffix
#define T_CONST 0x20   // the contents of this variable cannot be changed
#define T_BLOCKED 0x40 // Hash table entry blocked after ERASE
#ifdef STRUCTENABLED
#define T_STRUCT 0x80 // variable is a structure type
#define TypeMask(a) ((a) & (T_NBR | T_INT | T_STR | T_STRUCT))
#else
#define TypeMask(a) ((a) & (T_NBR | T_INT | T_STR))
#endif

// namelen field in vartbl is used exclusively for flag bits (length no longer stored)
#define NAMELEN_EXPLICIT 0x80 // Bit 7: variable had explicit type suffix ($, %, !)
#define NAMELEN_STATIC 0x40   // Bit 6: static variable (dot in name is naming convention)

/* ============================================================================
 * Token types
 * ============================================================================ */
#define T_INV 0     // an invalid token
#define T_NA 0      // an invalid token
#define T_CMD 0x10  // a command
#define T_OPER 0x20 // an operator
#define T_FUN 0x40  // a function (also used for a function that can operate as a command)
#define T_FNA 0x80  // a function that has no arguments

#define C_BASETOKEN 0x80 // the base of the token numbers

/* ============================================================================
 * Program line flags
 * ============================================================================ */
#define T_CMDEND 0  // end of a command
#define T_NEWLINE 1 // Single byte indicating the start of a new line
#define T_LINENBR 2 // three bytes for a line number
#define T_LABEL 3   // variable length indicating a label

// Phase A1: every T_NEWLINE token is followed by a 1-byte placeholder.
// The placeholder is currently always written as T_NEWLINE_SKIP_NONE (0xFE)
// -- a non-zero sentinel chosen so it cannot be confused with the program
// terminator (two consecutive 0 bytes) by per-line flash-write loops, nor
// with flash-erased state (0xFF), nor with any token byte.  Code that
// advances past a T_NEWLINE token must skip T_NEWLINE_HDR bytes total.
// Callers that only TEST for T_NEWLINE (e.g. sanity checks) or that
// already lookahead via p[1] are unaffected.
#define T_NEWLINE_HDR 2
#define T_NEWLINE_SKIP_NONE 0xFE

#define E_END 255 // dummy last operator in an expression

/* ============================================================================
 * Variable finding flags (used in findvar() function)
 * ============================================================================ */
#define V_FIND 0x0000        // straight forward find, if not found it is created and set to zero
#define V_NOFIND_ERR 0x0200  // throw an error if not found
#define V_NOFIND_NULL 0x0400 // return a null pointer if not found
#define V_DIM_VAR 0x0800     // dimension an array
#define V_LOCAL 0x1000       // create a local variable
#define V_EMPTY_OK 0x2000    // allow an empty array variable. ie, var()
#define V_FUNCT 0x4000       // we are defining the name of a function
#define V_DIM_NEW 0x8000     // declaration must be a NEW variable; error "$ already declared" if it exists.
                             // Lets DIM/LOCAL collapse the historical "check then create" pair of
                             // findvar() calls into a single call.

/* ============================================================================
 * Struct member array protection macro
 * Use after findvar() to error if struct member arrays are used where not supported
 * ============================================================================ */
#ifdef STRUCTENABLED
#define CHECK_STRUCT_MEMBER_ARRAY()                                              \
    do                                                                           \
    {                                                                            \
        if ((VREC(g_VarIndex)->type & T_STRUCT) && g_StructMemberType != 0 &&            \
            DimIsRealArray(RAW_DIM((*VREC(g_VarIndex)), 0)))                             \
            StandardError(47);                                                   \
    } while (0)
#else
#define CHECK_STRUCT_MEMBER_ARRAY() ((void)0)
#endif

/* The type and string size of what findvar() last found: a structure member's own, else the variable's. */
#ifdef STRUCTENABLED
#define FoundType() (g_StructMemberType ? g_StructMemberType : VREC(g_VarIndex)->type)
#define FoundSize() ((g_StructMemberType & T_STR) ? g_StructMemberSize : VREC(g_VarIndex)->size)
#else
#define FoundType() (VREC(g_VarIndex)->type)
#define FoundSize() (VREC(g_VarIndex)->size)
#endif

/* ============================================================================
 * Expression evaluation flags
 * ============================================================================ */
#define E_NOERROR true
#define E_ERROR 0
#define E_DONE_GETVAL 0b10

/* ============================================================================
 * Boolean type definition
 * ============================================================================ */
#if !defined(BOOL_ALREADY_DEFINED)
#define BOOL_ALREADY_DEFINED
    typedef enum _BOOL
    {
        FALSE = 0,
        TRUE
    } BOOL;
#endif

#ifndef true
#define true 1
#endif

#ifndef false
#define false 0
#endif

/* ============================================================================
 * Constants
 * ============================================================================ */
#define MAXLINENBR 65001 // maximum acceptable line number
#define NOLINENBR (MAXLINENBR + 1)

/* ============================================================================
 * Utility macros
 * ============================================================================ */

/* Skip whitespace - finishes with x pointing to the next non-space char */
#define skipspace(x)  \
    while (*x == ' ') \
    x++

/* Skip to the next element - finishes pointing to the zero char that precedes an element */
#define skipelement(x) \
    while (*x)         \
    x++

/* Skip to the next line */
#define skipline(x)                                           \
    while (!(x[-1] == 0 && (x[0] == T_NEWLINE || x[0] == 0))) \
    x++

/* Find a token - finishes pointing to the token or zero char if not found in the line */
#define findtoken(x)          \
    while (*x != (tkn) && *x) \
    x++

#define IsDigitinline(a) ((a) >= '0' && (a) <= '9')
    /*static inline char mytoupper(char c)
    {
        uint32_t x = (uint32_t)c;
        uint32_t mask = (x - 'a' <= 'z' - 'a') ? 0x20 : 0x00;
        return (char)(x - mask);
    }*/
    static inline __attribute__((always_inline)) int mytoupper(int c)
    {
        if ((unsigned)(c - 'a') < 26u)
            c &= ~0x20;
        return c;
    }
#ifdef rp2350
#define isnamestart(c) (name_start_tbl[((uint8_t)(c))])
#define isnamechar(c) (name_char_tbl[((uint8_t)(c))])
#define isnameend(c) (name_end_tbl[((uint8_t)(c))])
#else
#define isnamestart(c) (isalpha((unsigned char)(c)) || (c) == '_')
#define isnamechar(c) (isalnum((unsigned char)(c)) || (c) == '_' || (c) == '.' || (c) == 0x1e)
#define isnameend(c) (isalnum((unsigned char)(c)) || (c) == '_' || (c) == '.' || (c) == '$' || (c) == '!' || (c) == '%')
#endif

/* Token table access macros - safer versions that evaluate parameter only once */
#define tokentype(i) ({                                      \
    unsigned int _idx = (i) - C_BASETOKEN;                   \
    (_idx < (TokenTableSize - 1)) ? tokentbl[_idx].type : 0; \
})

#define tokenfunction(i) ({                                                 \
    unsigned int _idx = (i) - C_BASETOKEN;                                  \
    (_idx < (TokenTableSize - 1)) ? tokentbl[_idx].fptr : tokentbl[0].fptr; \
})

#define tokenname(i) ({                                                        \
    unsigned int _idx = (i) - C_BASETOKEN;                                     \
    (_idx < (TokenTableSize - 1)) ? tokentbl[_idx].name : (unsigned char *)""; \
})

#define commandfunction(i) ({                                                               \
    ((unsigned int)(i) < (CommandTableSize - 1)) ? commandtbl[i].fptr : commandtbl[0].fptr; \
})

#define commandname(i) ({                                                                    \
    ((unsigned int)(i) < (CommandTableSize - 1)) ? commandtbl[i].name : (unsigned char *)""; \
})

/* Argument parsing macros */
#define getargs(x, y, s)                               \
    unsigned char argbuf[STRINGSIZE + STRINGSIZE / 2]; \
    unsigned char *argv[y];                            \
    int argc;                                          \
    makeargs(x, y, argbuf, argv, &argc, s)

#ifdef rp2350
#define getcsargs(x, y)                                \
    unsigned char argbuf[STRINGSIZE + STRINGSIZE / 2]; \
    unsigned char *argv[y];                            \
    int argc;                                          \
    MakeCommaSeparatedArgs(x, y, argbuf, argv, &argc)
#else
#define getcsargs(x, y)                                \
    unsigned char argbuf[STRINGSIZE + STRINGSIZE / 2]; \
    unsigned char *argv[y];                            \
    int argc;                                          \
    makeargs(x, y, argbuf, argv, &argc, (unsigned char *)",")
#endif

/* The same for a command that holds something (a record, a buffer, a setting) while it works out its arguments: if a
   FUNCTION is called in one, it and the values before it are worked out here, before the command has looked at anything
   (ArgsFirst). getcsvaluesbut: which arguments are not values, ARG_LEAVE() of an array or a variable to be written and
   ARG_WORD() of one that can be a word, such as OFF. */
#define getcsvalues(x, y) getcsvaluesbut(x, y, 0)
#define getcsvaluesbut(x, y, not) \
    getcsargs(x, y);              \
    ArgsFirst(argv, argc, not)
#define ARG_LEAVE(n) (1u << (n)) // (0 the first, to 15)
#define ARG_WORD(n) (0x10000u << (n))
#define T_VALUE 0x10   // in an argument's text a value already worked out follows: a letter (Stream.h), or
#define T_WORKEDOUT '!' // this, its type and the value itself (ArgsFirst)

    /* ============================================================================
     * Type definitions
     * ============================================================================ */
    typedef uint16_t CommandToken;

    /* Variable table structure */
    typedef struct s_vartbl
    {
        unsigned char name[MAXVARLEN];
        unsigned char type;
        unsigned char level;
        unsigned char size;
        unsigned char namelen;
#ifdef rp2350
        int __attribute__((aligned(4))) dimtbl[MAXDIM];
#else
    short __attribute__((aligned(4))) dimtbl[MAXDIM];
#endif
        union u_val
        {
            MMFLOAT f;
            long long int i;
            MMFLOAT *fa;
            long long int *ia;
            unsigned char *s;
        } val;
    } vartbl_val;

#ifdef STRUCTENABLED
    /* Structure member definition */
    typedef struct s_structmember
    {
        unsigned char name[MAXVARLEN]; // Member name
        unsigned char type;            // T_NBR, T_STR, T_INT, or T_STRUCT
        unsigned char size;            // For strings: max length; for nested struct: struct index
        int offset;                    // Byte offset within structure
        short dimtbl[MAXDIM];          // Array dimensions (0 = not an array)
    } structmember_val;

    /* Structure type definition */
    typedef struct s_structdef
    {
        unsigned char name[MAXVARLEN];                     // Structure type name
        int num_members;                                   // Number of members
        struct s_structmember members[MAX_STRUCT_MEMBERS]; // Member definitions
        int total_size;                                    // Total size in bytes
    } structdef_val;
#endif

/* ============================================================================
 * Array dimension access
 *
 * dimtbl[i] holds the DECLARED UPPER BOUND of dimension i.  Two values are
 * reserved and can never be a real upper bound:
 *      0   not an array, and it terminates the scan that counts dimensions
 *     -1   an unbound empty array parameter, eg  SUB s(a())
 * The element count of a dimension is DimElements(): the upper bound plus one,
 * less OPTION BASE.  Because zero is reserved, an upper bound of zero (a one
 * element dimension under OPTION BASE 0) has no natural encoding; DIM_ONE is
 * the value reserved to carry it.
 *
 * Read a slot through the accessors below rather than indexing dimtbl[].
 * RAW_DIM() is for the places that must see the value as stored: the dimension
 * scan, whole table copies, the reserved value tests, and the short string that
 * findvar() stores in dimtbl[1..].
 * ============================================================================ */

#define DIM_ONE (-2) // reserved encoding for an upper bound of 0

// Set to 0 and no DIM_ONE is ever stored, every accessor below expands to the
// expression it replaced, and single element dimensions are refused as they
// always were - useful for bisecting a regression back to this change.
#define DIM_DECODE_ENABLED 1

#define RAW_DIM(v, i) ((v).dimtbl[i]) // the value as stored
#define DIM_TABLE(v) ((v).dimtbl)     // the whole table, for copies

#if DIM_DECODE_ENABLED
#define DimUpper(d) ((d) == DIM_ONE ? 0 : (d))
#define DimIsRealArray(d) ((d) > 0 || (d) == DIM_ONE)
#define DimEncode(d) ((d) == 0 ? DIM_ONE : (d)) // apply on every store of an upper bound
#else
#define DimUpper(d) (d)
#define DimIsRealArray(d) ((d) > 0)
#define DimEncode(d) (d)
#endif

// DimIsRealArray() asks whether a slot holds a real dimension: on dimtbl[0]
// that means the variable is an array (and not an unbound parameter), on
// dimtbl[i] that dimension i is present.
#define DimElements(d) (DimUpper(d) + 1 - g_OptionBase)
#define DimIsScalar(d) ((d) == 0)     // dimtbl[0]: this variable is not an array
#define DimIsEnd(d) ((d) == 0)        // dimtbl[i]: no further dimension
#define DimIsAllocated(d) ((d) != 0)  // dimtbl[0]: an array or an array parameter
#define DimIsEmptyParam(d) ((d) == -1)

    /* Hash table structure */
    typedef struct s_hash
    {
        short hash;
        short level;
    } hash_val;
    // g_hashlist records every live local, so it must hold as many as OPTION LOCAL
    // VARIABLES can allow (not just the default MAXLOCALVARS)
#define MAXLOCALLIST (MAXVARS - 32)
/* The stack the running code is on, and the floor it must stay above (StackNearLimit).  USE_THREADS: a thread runs
   on a stack of its own, so the pointer in use is read (MSP or PSP) and StackFloor is the running thread's floor,
   heapend for the main program.  Without it, MSP and heapend as before. */
#ifdef USE_THREADS
#define READ_STACK_POINTER(v) __asm volatile("mov %0, sp" : "=r"(v))
    extern uint32_t StackFloor;
#else
#define READ_STACK_POINTER(v) __asm volatile("MRS %0, msp" : "=r"(v))
#define StackFloor heapend
#endif
    extern uint32_t heapend, stackwarn;
#ifdef USE_THREADS
    extern int LocalBase, LocalLimit; // the local slots the running thread may use (MMBasic.c)
#endif
#ifdef USE_THREADS
    extern struct s_hash *g_hashlist, g_hashlist_main[MAXLOCALLIST]; // the running thread's, and the main program's (Commands.h)
#else
    extern struct s_hash g_hashlist[MAXLOCALLIST];
#define g_hashlist_main g_hashlist
#endif

    /* Token table structure */
    struct s_tokentbl
    {
        unsigned char *name;
        unsigned char type;
        unsigned char precedence;
        void (*fptr)(void);
    };

    /* ============================================================================
     * External variables - Character classification tables
     * ============================================================================ */
    extern const unsigned char name_end_tbl[256];
    extern const unsigned char name_start_tbl[256];
    extern const unsigned char name_char_tbl[256];
    extern const unsigned char charmap[256];

    /* ============================================================================
     * External variables - Variable management
     * ============================================================================ */
    extern struct s_vartbl s_vartbl_val;
    void NameIndexForget(void);  // the heap has been wiped (InitHeap)
    void NameIndexFree(void);    // before RestoreContext puts back another heap
    void NameIndexRebuild(void); // RestoreContext has put back another heap
    /* A variable's record is reached through its number: VREC(i).  Every
       record is in a chunk of VARCHUNK records in the SRAM heap - in PSRAM
       only when the SRAM heap is full (GetVarMemory) - and never moves while
       the variable exists.  RUN takes the chunks for the globals the program
       declares before anything else (VarChunkReserve, RP2350 with PSRAM).
       A global's comes from a chunk as the
       global is made; a chunk of local slots (32 numbers on the local stack)
       gets its records the first time the stack reaches it, and keeps them for
       the run.  A slot with no record of its own (a free or blocked global, or
       local numbers the stack has not reached) points at a shared placeholder
       record, so a probe or a walker reads every slot the same way. */
    extern struct s_vartbl *g_slotrec[MAXVARS];
    #define VREC(i) (g_slotrec[(i)]) // the record of variable i
    #define VARCHUNK 32              // records per chunk: 7 pages on the RP2040, 8 on the RP2350
    struct s_varmem
    {
        struct s_vartbl *chunk[MAXVARS / VARCHUNK + 1]; // the chunks of globals' records, in the heap
        struct s_vartbl *lchunk[MAXLOCALLIST / VARCHUNK + 1]; // local slots 32k.. 32k+31's records, or NULL
        int chunks;
        int cur;                     // the chunk records are being handed out from
        struct s_vartbl *next, *end; // its records not yet used
        struct s_vartbl *free;       // erased globals' records (newest first, linked through the name)
    };
    extern struct s_varmem g_varmem; // (SAVE CONTEXT keeps it with g_slotrec)
    void InitVarSlots(void);
    void VarChunksForget(void);
    void VarChunkSeed(void);
    void HeapReleaseForBuffer(void); // before a buffer of nearly the whole heap (see MMBasic.c)
    // a short string is kept in its own record (val.s == &dimtbl[1]), not in the heap: never free it
    #define VAR_INLINE_STR(r) ((void *)(r)->val.s == (void *)&(r)->dimtbl[1])

#ifdef STRUCTENABLED
    extern struct s_structdef *g_structtbl[MAX_STRUCT_TYPES]; // Array of pointers, allocated per-type
    extern int g_structcnt;
    extern int g_StructArg;          // Struct index for pending DIM AS structtype
    extern int g_StructMemberType;   // Type of struct member being accessed (0 if not a member access)
    extern int g_StructMemberOffset; // Offset of member within struct (for EXTRACT/INSERT/SORT)
    extern int g_StructMemberSize;   // Size of the member (for EXTRACT/INSERT/SORT)
    extern int g_ExprStructType;     // Struct type index from expression evaluation
#endif

    extern int g_varcnt;
    extern int g_Globalvarcnt;
    extern int g_Localvarcnt;
    extern int g_VarIndex;
    extern int g_LocalIndex;
#ifdef SUBPROFILE
    /* Local-variable frame tracking — see MMBasic.c */
    extern int g_localframe_base;
    #ifdef USE_THREADS
    extern int *g_framebase_stack, g_framebase_stack_main[MAXGOSUB];
#else
    extern int g_framebase_stack[MAXGOSUB];
#endif
    extern int g_framebase_sp;
    extern int g_current_sub_idx;
    #ifdef USE_THREADS
    extern int *g_subidx_stack, g_subidx_stack_main[MAXGOSUB];
#else
    extern int g_subidx_stack[MAXGOSUB];
#endif
    extern uint64_t *g_subentry_us;
#endif
    extern uint32_t *g_perf_cmdcount;
    extern uint32_t *g_perf_subcall_count;
    extern uint64_t *g_perf_subtime_us;
    extern uint64_t *g_perf_subexcl_us;
    extern int g_option_profiling;
    void EnterLocalFrame(void);
    void LeaveLocalFrame(void);
    void ProfilingAlloc(void);
    void ProfilingFree(void);
    /* PC sampler (OPTION PROFILING ON, SAMPLE): key -> sample count */
    typedef struct
    {
        uint32_t key, n;
    } pcs_ent_t;
    extern pcs_ent_t *g_pcs_pc, *g_pcs_line;
    extern uint32_t g_pcs_size, g_pcs_samples, g_pcs_dropped, g_pcs_dropped_line;
    void PcsStart(int entries);
    void PcsStop(void);
    /* ============================================================================
     * External variables - Options and settings
     * ============================================================================ */
    extern int g_OptionBase;
    extern unsigned char OptionExplicit, OptionEscape, OptionConsole;
    extern uint64_t EscapeOff;
#ifdef PICOMITEWEB
    extern uint64_t ExplicitOff;
#endif
#define LEVELBIT (1ull << (g_LocalIndex & 63))
    unsigned char *RawString(unsigned char *p);
    /* is q in the variable that is to go; and what each has of the program's variables while its command goes on */
    bool Kept(const volatile void *q);
    void NoneKept(void);
    const char *AnyKept(void), *KeptIn(int slot);
    unsigned char *VarData(struct s_vartbl *r);
    int VarAt(const void *p);
    bool VarOwns(const void *p);
    extern uint32_t ProgramStamp;
    extern int maxlocalvars, maxglobalvars; // (OPTION LOCAL VARIABLES)
    bool AudioKeeps(void), DmaKeeps(void);
#ifdef GUICONTROLS
    bool GuiKeeps(void);
    void GuiListsForget(void);
#endif
#ifdef PICOMITEWEB
    bool TCPClientKeeps(void);
#endif
    const char *ExtKeeps(void);
    extern bool OptionNoCheck;
    extern unsigned char DefaultType;
    extern int OptionErrorSkip;
    extern int ExecDepth, ErrorSkipDepth; // (ON ERROR SKIP's count: see ExecuteProgram)

    /* ============================================================================
     * External variables - Token tables
     * ============================================================================ */
    extern int CommandTableSize, TokenTableSize;
    extern const struct s_tokentbl tokentbl[];
    extern const struct s_tokentbl commandtbl[];
    /* True when p starts a statement that is a command: two token bytes whose
       decoded number is inside commandtbl and names a command. Two adjacent
       one-byte function or operator tokens (^^) pass the byte test alone and
       decoded past the table's end. */
    static inline int commandtbl_is_cmd(const unsigned char *p)
    {
        if (!(p[0] >= C_BASETOKEN && p[1] >= C_BASETOKEN))
            return 0;
        unsigned int t = ((unsigned int)(p[0] & 0x7f)) | ((unsigned int)(p[1] & 0x7f) << 7);
        return t < (unsigned int)(CommandTableSize - 1) && (commandtbl[t].type & T_CMD);
    }

    extern unsigned char tokenTHEN, tokenELSE, tokenGOTO, tokenEQUAL, tokenTO, tokenSTEP;
    extern unsigned char tokenWHILE, tokenUNTIL, tokenGOSUB, tokenAS, tokenFOR;

    extern unsigned short cmdIF, cmdENDIF, cmdEND_IF, cmdELSEIF, cmdELSE_IF, cmdELSE;
    extern unsigned short cmdSELECT_CASE, cmdFOR, cmdNEXT, cmdWHILE, cmdENDSUB, cmdENDFUNCTION;
    extern unsigned short cmdLOCAL, cmdSTATIC, cmdCASE, cmdDO, cmdLOOP, cmdCASE_ELSE, cmdEND_SELECT;
    extern unsigned short cmdSUB, cmdFUN, cmdCSUB, cmdIRET, cmdComment, cmdEndComment;
#ifdef STRUCTENABLED
    extern unsigned short cmdTYPE, cmdEND_TYPE;
#endif

    /* ============================================================================
     * External variables - Error handling
     * ============================================================================ */
    extern volatile int MMAbort;
    extern bool AbortEnd; // CheckAbort is ending the program for a Ctrl-C: do_end drops queued COM output
    extern jmp_buf mark;
    extern jmp_buf jmprun;
    extern jmp_buf ErrNext;
    extern unsigned char BreakKey;
    extern int MMerrno;
    extern int MMerrline;
    extern char MMErrMsg[MAXERRMSG];

    /* ============================================================================
     * External variables - Program execution
     * ============================================================================ */
    extern int ProgMemSize;
    extern int NextData;
    extern unsigned char *NextDataLine;
    extern unsigned char *CurrentLinePtr, *SaveCurrentLinePtr;
    extern unsigned char *ContinuePoint;
    extern int ContinueLocalIndex;
    extern unsigned char *ContinueLine;
    extern unsigned char *ContinueProgram;
    extern bool ProgramRunStarted; // RUN started a program (do_run): its running off the end is an implied END
    extern int ProgramChanged;

    extern unsigned char *LibMemory;
    /* Is a library active - the flash one, or (RP2350) a RAM library loaded by
       LIBRARY LOAD file$, RAM, which shadows the flash library while it lasts. */
#ifdef rp2350
    extern unsigned char *RamLibMemory;
#define LibPresent() (RamLibMemory != NULL || Option.LIBRARY_FLASH_SIZE == MAX_PROG_SIZE)
    void RamLibRelease(void);
#else
#define LibPresent() (Option.LIBRARY_FLASH_SIZE == MAX_PROG_SIZE)
#define RamLibRelease() ((void)0)
#endif
    extern unsigned char *ProgMemory;
    extern int PSize;

    extern unsigned char *subfun[];
    extern unsigned char *CmdTokenPtr;

    /* ============================================================================
     * External variables - Buffers
     * ============================================================================ */
    extern unsigned char inpbuf[];
    extern unsigned char tknbuf[];
    extern unsigned char lastcmd[];
    extern unsigned char PromptString[MAXPROMPTLEN];

    /* ============================================================================
     * External variables - Operator arguments and results
     * ============================================================================ */
    extern MMFLOAT farg1, farg2, fret;
    extern long long int iarg1, iarg2, iret;
    extern unsigned char *sarg1, *sarg2, *sret;
    extern int targ;

    /* ============================================================================
     * External variables - Command execution
     * ============================================================================ */
    extern int cmdtoken;
    extern unsigned char *cmdline;
    extern unsigned char *nextstmt;
    extern unsigned char *ep;

    /* ============================================================================
     * External variables - Miscellaneous
     * ============================================================================ */
    extern int multi;
    extern const char *tokenise_refusal;
    extern int tokenise_insub;
    extern int emptyarray;
    extern int g_FunReturnArrayCount;
    extern int TempStringClearStart;

#if defined(MMFAMILY)
    extern unsigned char FunKey[NBRPROGKEYS][MAXKEYLEN + 1];
#endif

#if defined(MMFAMILY) || defined(DOS)
    extern unsigned char *ModuleTable[MAXMODULES];
    extern int NbrModules;
#endif

    /* ============================================================================
     * Function declarations - Error handling
     * ============================================================================ */
    void error(char *msg, ...);
    void SyntaxError(void);
    void StandardError(int n);
    void StandardErrorParam(int n, int m);
    void StandardErrorParam2(int n, int m, int l);
    void StandardErrorParam3(int n, int m, int l, int h);
    void StandardErrorParamS(int n, char *m);

    /* ============================================================================
     * Function declarations - Initialization and cleanup
     * ============================================================================ */
    void InitBasic(void);
    void ClearVars(int level, bool all);
    void ClearVarsOnly(bool all);
    void ClearStack(void);
    void ClearRuntime(bool all);
    void ClearProgram(bool psram);

    /* ============================================================================
     * Function declarations - Type conversions
     * ============================================================================ */
#ifndef MMBASIC_C_INTERNAL
    /* keep these in step with the copies in MMBasic.c */
    static inline int FloatToInt32(MMFLOAT x)
    {
        if (isnan(x) || x < LONG_MIN - 0.5 || x > LONG_MAX + 0.5) // NaN fails every comparison
            error("Number too large");
        return (x >= 0 ? (int)(x + 0.5) : (int)(x - 0.5));
    }
    static inline long long int FloatToInt64(MMFLOAT x)
    {
        if (isnan(x) || x < -9223372036854775808.0 || x >= 9223372036854775808.0) // and 2^63 is out of range
            error("Number too large");
        if ((x < -0xfffffffffffff) || (x > 0xfffffffffffff))
            return (long long int)(x);
        return (x >= 0 ? (long long int)(x + 0.5) : (long long int)(x - 0.5));
    }
#else
int FloatToInt32(MMFLOAT);
long long int FloatToInt64(MMFLOAT x);
#endif
    void IntToStrPad(char *p, long long int nbr, signed char padch, int maxch, int radix);
    void IntToStr(char *strr, long long int nbr, unsigned int base);
    void FloatToStr(char *p, MMFLOAT f, int m, int n, unsigned char ch);

    /* ============================================================================
     * Function declarations - Argument and expression parsing
     * ============================================================================ */
    void makeargs(unsigned char **tp, int maxargs, unsigned char *argbuf, unsigned char *argv[], int *argc, unsigned char *delim);
    void MakeCommaSeparatedArgs(unsigned char **tp, int maxargs, unsigned char *argbuf, unsigned char *argv[], int *argc);

    /* ============================================================================
     * Common data marshalling for the I2C / SPI / ONEWIRE READ/WRITE commands.
     * The caller runs getcsargs() and validates its own leading fixed arguments,
     * then passes its local argv/argc plus 'dataidx' (the argv index of the first
     * data argument) and 'len' (the declared number of items to transfer).
     * All variants accept the same three forms:
     *   1. a list of individual expressions / lvalues (count == len, array elements allowed)
     *   2. a single numeric or integer array referenced with empty brackets  e.g. array()
     *   3. a single string variable long enough to supply / hold len bytes
     * ============================================================================ */
#define COMMS_RXD_FLOAT 0
#define COMMS_RXD_INT 1
#define COMMS_RXD_STRING 2
#define COMMS_RXD_LIST 3
    typedef struct s_CommsRxItem
    {
        void *ptr; // storage for one target variable / array element
        int isint; // 1 = integer (long long int) target, 0 = float (MMFLOAT) target
    } CommsRxItem;
    typedef struct s_CommsRxDest
    {
        int kind;          // one of COMMS_RXD_*
        void *ptr;         // FLOAT/INT/STRING: base pointer (STRING already past the length byte)
        CommsRxItem *list; // LIST: array of 'len' resolved targets (temp memory, lives for the command)
        int len;           // number of items
    } CommsRxDest;
    void GetCommsTxData(unsigned char *argv[], int argc, int dataidx, int len, unsigned int *buf);
    void GetCommsRxDest(unsigned char *argv[], int argc, int dataidx, int len, CommsRxDest *dest);
    void PutCommsRxData(CommsRxDest *dest, unsigned int *buf);
    void *DoExpression(unsigned char *p, int *t);
    unsigned char *evaluate(unsigned char *p, MMFLOAT *fa, long long int *ia, unsigned char **sa, int *ta, int noerror);
    unsigned char *doexpr(unsigned char *p, MMFLOAT *fa, long long int *ia, unsigned char **sa, int *oo, int *t);
    MMFLOAT getnumber(unsigned char *p);
    long long int getinteger(unsigned char *p);
    long long int getint(unsigned char *p, long long int min, long long int max);
    unsigned char *getstring(unsigned char *p);
    unsigned char *skipvar(unsigned char *p, int noerror);
    unsigned char *skipexpression(unsigned char *p);
    unsigned char *getclosebracket(unsigned char *p);
    unsigned char *GetAssignedValue(unsigned char *p);
    MMFLOAT getfloat(unsigned char *p, MMFLOAT min, MMFLOAT max);
    /* ============================================================================
     * Function declarations - Variable management
     * ============================================================================ */
    void *findvar(unsigned char *, int);
    void erasearray(unsigned char *n);
    int FunctionType(unsigned char *p);
    void cmd_localvars(unsigned char *p);
    int GetLocalVarHashSize(void);
    void ArgsFirst(unsigned char **argv, int argc, unsigned int not);                                // the arguments' values, if one calls a FUNCTION (getcsvalues)
    unsigned char *WorkedOut(unsigned char *p, MMFLOAT *fa, long long int *ia, unsigned char **sa, int *ta);
    int CallsFunction(unsigned char *p, int o);                                                       // can the expression at p run a FUNCTION (o: E_END, or the operator before it)
    unsigned char *StringKept(unsigned char *s, unsigned char *p, int o);                             // s, or a copy of it if so
    unsigned char *getstringkept(unsigned char **argv, int argc, int i);                              // getstring(argv[i]), safe from FUNCTIONs in the arguments after it
    unsigned char *argstringkept(unsigned char *s, unsigned char **argv, int argc, int i);            // the same when argv[i] has been evaluated: its string is s
    void EraseAllowed(void);                                                                          // ERASE, REDIM, SAVE CONTEXT CLEAR, LOAD CONTEXT: an error in a FUNCTION
    void LiveFromHere(void);                                                                          // the calls and locals there now are over (the prompt, MM.END)
    extern int LiveCalls, LiveLocals;
    int IsGlobalData(void *data);   // a pointer kept past the statement must be to a global's data
    void RequireGlobal(void *data); // (the error when it is not)
    void LocalTopRestore(void); // P6 F2: the local stack's height after a context is restored
    void SubLayoutForget(void); // P6 F1: the parameter lists read (with the symbol bindings)
    void SubLayoutFree(void);
    int GetGlobalVarHashSize(void);
    uint32_t erase(char *p, bool nofree);
    /* ============================================================================
     * Function declarations - Tokenization and execution
     * ============================================================================ */
    int tokenise(int console);
    int LetNeeded(const unsigned char *p);
    void ExecuteProgram(unsigned char *);
    void AddProgramLine(int append);
    int GetCommandValue(unsigned char *n);
    int GetTokenValue(unsigned char *n);

    /* ============================================================================
     * Function declarations - Program navigation
     * ============================================================================ */
    unsigned char *findline(int, int);
    unsigned char *findlabel(unsigned char *labelptr);
    unsigned char *LabelFind(unsigned char *labelptr);
    unsigned char *GetNextCommand(unsigned char *p, unsigned char **CLine, unsigned char *EOFMsg);
    int GetLineLength(unsigned char *p);
    int CountLines(unsigned char *target);

    /* ============================================================================
     * Function declarations - String operations
     * ============================================================================ */
    void makeupper(unsigned char *p);
    unsigned char *checkstring(unsigned char *p, unsigned char *tkn);
    unsigned char *MtoC(unsigned char *p);
    unsigned char *CtoM(unsigned char *p);
    void Mstrcpy(unsigned char *dest, unsigned char *src);
    void Mstrcat(unsigned char *restrict dest, const unsigned char *restrict src);
    /* String cores: the operation without the parsing (see Functions.c).
       Plain arguments, a destination the CALLER owns, no sret/targ, and no
       error() - they clamp, and the fun_ wrapper does the validating. Shared
       by the interpreter and, through the CallTable, by CSUBs. */
    unsigned char *StrLeft(unsigned char *dst, const unsigned char *s, int n);
    unsigned char *StrRight(unsigned char *dst, const unsigned char *s, int n);
    unsigned char *StrCase(unsigned char *dst, const unsigned char *s, int upper);
    unsigned char *StrMid(unsigned char *dst, const unsigned char *s, int spos, int nbr);
    unsigned char *StrChar(unsigned char *dst, int c);
    unsigned char *StrFill(unsigned char *dst, int ch, int n);
    int StrInstr(const unsigned char *s1, const unsigned char *s2, int start);
    unsigned char *StrFormat(unsigned char *dst, MMFLOAT f, long long int i64,
                             int isint, int m, int n, int ch);
    MMFLOAT RndVal(void);
    MMFLOAT TimerVal(void);
    void TimerSet(long long int ms);
    int StrVal(const unsigned char *p, MMFLOAT *f, long long int *i);
    int Mstrcmp(const unsigned char *s1, const unsigned char *s2);
    unsigned char *getCstring(unsigned char *p);
    unsigned char *getFstring(unsigned char *p);
    unsigned char *Fstring(unsigned char *s);
    char *fstrstr(const char *s1, const char *s2);
    void str_replace(char *target, const char *needle, const char *replacement, uint8_t ignore);
    extern int str_replace_toolong; // set by str_replace/STR_REPLACE when the result would not fit a line
    void MIPS16 STR_REPLACE(char *target, const char *needle, const char *replacement, uint8_t ignore);

/* ============================================================================
 * Function declarations - Comparison and utilities
 * ============================================================================ */
#if defined(__PIC32MX__)
    inline int str_equal(const unsigned char *s1, const unsigned char *s2);
#else
int str_equal(const unsigned char *s1, const unsigned char *s2);
#endif

    // Compare two areas of memory, ignoring case differences.
    // Returns true if they are equal (ignoring case) otherwise returns false.
    static inline int mem_equal(unsigned char *s1, unsigned char *s2, int i)
    {
        if (mytoupper(*(unsigned char *)s1) != mytoupper(*(unsigned char *)s2))
            return 0;
        while (--i)
        {
            if (mytoupper(*(unsigned char *)++s1) != mytoupper(*(unsigned char *)++s2))
                return 0;
        }
        return 1;
    }

    /* ============================================================================
     * Function declarations - Subroutines and functions
     * ============================================================================ */
    void DefinedSubFun(int iscmd, unsigned char *cmd, int index, MMFLOAT *fa, long long int *i64, unsigned char **sa, int *t);
    int FindSubFun(unsigned char *p, int type);
    int PrepareProgram(int ErrAbort);        // Returns 0 on success, 1 on error (message in PreprogramErrMsg)
    extern char PreprogramErrMsg[];          // Error message from PrepareProgram if it fails
    extern unsigned char *PreprogramErrLine; // Line pointer where PrepareProgram error occurred
    void PrintPreprogramError(void);         // Print PrepareProgram error with line info
    extern int ProgramValid;                 // 0 = program has errors (cannot run), 1 = valid/runnable

    /* ============================================================================
     * IF / ELSEIF / ELSE / ENDIF jump table
     *
     * Built once (per region) by PrepareProgram so that cmd_if's false branch
     * and cmd_else can locate the next sibling arm / matching ENDIF in O(log N)
     * instead of doing a linear scan of ProgMemory every execution.
     *
     * Each entry's `tok` is the address of the IF / ELSEIF / ELSE command
     * token (the byte at which commandtbl_decode sees the token) inside
     * ProgMemory or LibMemory.
     * `next_arm`  points at the next ELSEIF / ELSE / ENDIF token at the
     *             same nesting level (or the matching ENDIF if this is the
     *             last arm).
     * `endif_tok` points at the matching ENDIF token (same value for every
     *             arm of one IF construct).
     * `line_ptr`  is the T_NEWLINE that begins the line containing
     *             next_arm — used to set CurrentLinePtr when re-entering
     *             cmd_if for an ELSEIF.
     * ============================================================================ */
    struct iftab_entry
    {
        unsigned char *tok;
        unsigned char *next_arm;
        unsigned char *endif_tok;
        unsigned char *line_ptr;
    };

    void IfTableBuild(void);                               // build for both ProgMemory and LibMemory
    void IfTableForget(void);                              // after InitHeap: the pointer is dangling
#ifdef STRUCTENABLED
    void StructTableForget(void);                         // ditto for the TYPE definitions
    void StructTableFree(void);
    void JsonArenaForget(void);                           // ditto for JSON$'s parse arena (WEB builds)
#endif
    void IfTableFree(void);                                // free all entries
    struct iftab_entry *IfTableLookup(unsigned char *tok); // NULL if not found

    /* ============================================================================
     * Phase A3: line skip-byte verifier
     * ============================================================================ */
    // When non-zero, PrepareProgram walks the program after tokenisation and
    // checks that every T_NEWLINE skip byte either points to the next
    // T_NEWLINE/end of program, or is T_NEWLINE_SKIP_NONE.  Mismatches are
    // reported via MMPrintString but do not abort.  Cost is one O(N) walk
    // per RUN.  Default is 0 (off).
    extern int g_verify_line_skip;
    int VerifyLineSkipBytes(unsigned char *start); // returns number of mismatches

    /* ============================================================================
     * Function declarations - I/O
     * ============================================================================ */
    void MMPrintString(char *s);
    void MMfputs(unsigned char *p, int filenbr);

    /* ============================================================================
     * Function declarations - Miscellaneous
     * ============================================================================ */
    int CheckEmpty(char *p);
    void checkend(unsigned char *p);
    void InsertLastcmd(unsigned char *s);
    unsigned char *GetIntAddress(unsigned char *p);

#ifdef __cplusplus
}
#endif

/* Threads (core/Thread.c, docs/Threads_PicoMite_Review.md): what the rest of the firmware calls, each nothing at all
   without USE_THREADS (CMakeLists.txt, THREADS_VARIANTS). */
/* A WEB or BLUETOOTH command's wait feeds Bluetooth as well, on the builds with a Bluetooth host: its SBC encoder and a
   USB dongle are served only by bt_keyboard_poll (ProcessBT), which the network's waits did not call, so a speaker's
   stream stopped for as long as one waited (18 December 2026: 1.4 s while a TLS connection opened through the USB Wi-Fi
   adapter, on a Pico Computer 3 without its radio chip). It does nothing inside the network's callbacks (WebInCallback),
   and at most once a millisecond. */
#if defined(PICOMITEBTH) || defined(PICOMITEHDMIBTH)
void bt_netyield_poll(void);              // (bluetooth/BTKeyboard.c: bt_keyboard_poll, once a millisecond at most)
#define NETYIELD_BT() bt_netyield_poll()
#else
#define NETYIELD_BT() do { } while (0)
#endif
#ifdef USE_THREADS
#include "Thread.h"
#define THREAD_MAIN_ONLY() ThreadMainOnly() // a command only the main program may run: RUN, CHAIN, NEW and the rest
#define THREADS_NONE() ThreadsNone()       // a command refused while the program has a thread: ERASE, CLEAR and others
#define THREADS_STOP() ThreadsStop()       // the program is ending: no other thread runs from here on
#define THREADS_END() ThreadsEnd()         // the program is being replaced: its threads end with it
#define INTMAY(r) IntMay((char *)(r))      // an interrupt source's routine: may its thread take it now (Thread.c)
#define NetYield() do { if (ThreadCount) ThreadPoll(); NETYIELD_BT(); } while (0) // a WEB or BLUETOOTH command's wait: the others run
    char *IntScan(void);                   // the routine of a source that is due, without running it (MM_Misc.c)
#else
#define THREAD_MAIN_ONLY() do { } while (0)
#define THREADS_NONE() do { } while (0)
#define THREADS_STOP() do { } while (0)
#define THREADS_END() do { } while (0)
#define INTMAY(r) 1
#define NetYield() do { NETYIELD_BT(); } while (0)
#define THREAD_HOLD_BEGIN() do { } while (0)
#define THREAD_HOLD_END() do { } while (0)
#endif

#include "Symbols.h" // names stored as symbols in a saved program
#include "Stream.h"  // the compiled statement stream (Route B)

#endif /* __MMBASIC_H */
       /*  @endcond */