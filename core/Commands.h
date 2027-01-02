/*
 * @cond
 * The following section will be excluded from the documentation.
 */
/* *********************************************************************************************************************
PicoMite MMBasic

commands.h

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
#include <stdbool.h>
#if !defined(INCLUDE_COMMAND_TABLE) && !defined(INCLUDE_TOKEN_TABLE)
#include "ffconf.h"
typedef struct s_forstack
{
    unsigned char *forptr;  // pointer to the FOR command in program memory
    unsigned char *nextptr; // pointer to the NEXT command in program memory
    void *var;              // value of the FOR variable
    unsigned char vartype;  // type of the variable
    unsigned char level;    // the sub/function level that the loop was created
    union u_totype
    {
        MMFLOAT f;       // the TO value if it is a float
        long long int i; // the TO value if it is an integer
    } tovalue;
    union u_steptype
    {
        MMFLOAT f;       // the STEP value if it is a float
        long long int i; // the STEP value if it is an integer
    } stepvalue;
} forstackval;
extern unsigned char topicbuff[STRINGSIZE];
extern unsigned char messagebuff[STRINGSIZE];
extern unsigned char addressbuff[20];

/* USE_THREADS: the interpreter's stacks are the running thread's own (docs/Threads_PicoMite_Review.md).  Each name
   points at its arrays, and ForLimit and the rest are how many entries it has.  The main program's are the *_main
   arrays, of the sizes they always were, and with no thread nothing else is ever pointed at.  Without USE_THREADS
   the names are those arrays and the limits the constants, as before: the code is the same. */
#ifdef USE_THREADS
extern struct s_forstack *g_forstack, g_forstack_main[MAXFORLOOPS + 1];
extern int ForLimit, DoLimit, GosubLimit, RestoreLimit;
#else
extern struct s_forstack g_forstack[MAXFORLOOPS + 1];
#define g_forstack_main g_forstack
#define ForLimit MAXFORLOOPS
#define DoLimit MAXDOLOOPS
#define GosubLimit MAXGOSUB
#define RestoreLimit MAXRESTORE
#endif
extern int g_forindex;
unsigned char *ForFindNext(unsigned char *p, unsigned char *vname, int vlen, unsigned char *errmsg);
extern unsigned char cmdlinebuff[STRINGSIZE];
extern bool ChainedProgram; // the running program was started by CHAIN, RAM CHAIN or FLASH CHAIN
#ifdef MMBASIC_FM
extern int fm_program_launched_from_fm;
extern char fm_relaunch_status[STRINGSIZE];
extern int fm_relaunch_status_valid;
extern int fm_suppress_error_output;
extern char fm_last_launched_bas[FF_MAX_LFN];
extern char fm_error_file[FF_MAX_LFN];
extern int fm_error_line;
extern int fm_error_char;
extern int fm_error_location_valid;
extern int fm_pending_edit_seek_valid;
extern int fm_pending_edit_seek_line;
extern int fm_pending_edit_seek_char;
extern int fm_sanitize_next_console_input;
#endif
typedef struct s_dostack
{
    unsigned char *evalptr;  // pointer to the expression to be evaluated
    unsigned char *loopptr;  // pointer to the loop statement
    unsigned char *doptr;    // pointer to the DO statement
    unsigned char level;     // the sub/function level that the loop was created
    unsigned char untiltest; // 1 if DO UNTIL (exits when condition becomes true)
    // DO fast path (see DoFastCompile in Commands.c): a "var OP number"
    // condition resolved once, so LOOP compares without the evaluator
    unsigned char fast_state; // DOFAST_UNTRIED, DOFAST_ON or DOFAST_OFF
    unsigned char fast_op;    // DOFAST_LT .. DOFAST_NE, applied to (var - limit)
    unsigned char fast_until; // 1 = the condition is an UNTIL: invert it
    unsigned char fast_flags; // DOFAST_VARINT: the variable is an integer; DOFAST_INTCMP: compare as integers
    int fast_varindex;        // the variable's g_vartbl slot (ERASE switches the fast path off)
    void *fast_var;           // the variable's value
    union
    {
        long long int i;
        MMFLOAT f;
    } fast_limit;
} dostackval;

#ifdef USE_THREADS
extern struct s_dostack *g_dostack, g_dostack_main[MAXDOLOOPS];
#else
extern struct s_dostack g_dostack[MAXDOLOOPS];
#define g_dostack_main g_dostack
#endif
extern int g_doindex;
#define DOFAST_UNTRIED 0 // s_dostack.fast_state
#define DOFAST_ON 1
#define DOFAST_OFF 2
unsigned char *DoFindLoop(unsigned char *p, CommandToken dotoken, unsigned char *errmsg);
void DoFastForget(int slot);

#ifdef USE_THREADS
extern unsigned char **gosubstack, **errorstack, **substack;
extern unsigned char *gosubstack_main[MAXGOSUB], *errorstack_main[MAXGOSUB], *substack_main[MAXGOSUB];
#else
extern unsigned char *gosubstack[MAXGOSUB];
extern unsigned char *errorstack[MAXGOSUB];
extern unsigned char *substack[MAXGOSUB];
#define gosubstack_main gosubstack
#define errorstack_main errorstack
#define substack_main substack
#endif
extern int gosubindex;
extern unsigned char g_DimUsed;

// extern unsigned char *GetFileName(char* CmdLinePtr, unsigned char *LastFilePtr);
// extern void mergefile(unsigned char *fname, unsigned char *MemPtr);
extern void MIPS16 ListFile(char *pp, int all);
extern void ListFilePaged(char *pp, int always_wait);
extern void ListProgram(unsigned char *p, int all);
extern void ListProgramPaged(unsigned char *prog);
extern unsigned char *llist(unsigned char *b, unsigned char *p);
extern unsigned char *CheckIfTypeSpecified(unsigned char *p, int *type, int AllowDefaultType);
#ifdef rp2350 // (cmd_dim's and Route B's compiled STATIC; on the RP2040 cmd_dim's alone)
extern void StaticVarName(unsigned char *VarName, unsigned char *arg);
extern void StaticLink(unsigned char *arg, int typeSave, int VIndexSave);
#endif

extern void MIPS16 ListNewLine(int *ListCnt, int all);
// definitions related to setting video off and on
extern const unsigned int CaseOption;
extern volatile bool Keycomplete;
extern char *KeyInterrupt;
extern int keyselect;
extern volatile int ConsoleRedirect;                // PicoMite.c: a command's output goes to #n (0 = the console)
extern int ConsoleRedirectDepth;                    // and the ExecDepth that command runs at
extern unsigned char *OutputRedirect(unsigned char *p); // reads LIST ALL's etc. "#n," and arms ConsoleRedirect
extern uint64_t g_flag;
#define TRACE_BUFF_SIZE 128

extern unsigned int BusSpeed;
extern unsigned char *OnKeyGOSUB;
extern unsigned char EchoOption;
extern unsigned char *GetFileName(unsigned char *CmdLinePtr, unsigned char *LastFilePtr);
extern void mergefile(unsigned char *fname, unsigned char *MemPtr);
extern volatile unsigned int ScrewUpTimer;
struct sa_data
{
    unsigned char *SaveNextDataLine;
    int SaveNextData;
};
extern void SaveContext(void);
extern void SaveContextClear(void);
extern void RestoreContext(int mode);
#define CONTEXT_LOAD 0	// LOAD CONTEXT
#define CONTEXT_KEEP 1	// LOAD CONTEXT KEEP
#define CONTEXT_BACK 2	// the end of EDIT FILE
#define CONTEXT_CHAIN 3 // the program CHAIN loaded gets the variables
extern bool ContextOut;		   // EDIT FILE has the program's variables in the saved context
extern void ContextTake(void); // from here,
extern void ContextBack(void); // and they are put back: at its end, or after an error in it
extern void do_end(bool ecmd);
#ifdef USE_THREADS
extern struct sa_data *datastore, datastore_main[MAXRESTORE];
#else
extern struct sa_data datastore[MAXRESTORE];
#define datastore_main datastore
#endif
extern void ForPush(void *var, int vartype, const unsigned char *forptr); // FOR's stack, before its values and after them
extern void ForSettle(void);                                              // (cmd_for and Stream.c)
extern unsigned char *const ForHalf;                                      // an entry whose values are not known: its forptr
extern unsigned char *IfResume;                                           // the IF whose THEN statement an interrupt cut short
struct s_printing
{ // a PRINT whose items are being worked out (cmd_print, on its own stack)
	struct s_printing *outer; // the one that it is in an item of, in a FUNCTION
	unsigned char *text;	  // what it has ready to go out
	int used, depth, line;	  // its length, ExecDepth, and ConsoleLine as the item began
	uint32_t landing;		  // where an error in it goes (PrintAbandoned)
	int *filecol;			  // the file's or COM port's column, NULL for the console
};
extern struct s_printing *Printing; // the innermost (NULL: none), each thread's own
int PrintColumn(void);				// the column that POS and TAB() go by
void PrintAbandoned(void);			// an error is about to go to ErrNext
#define STATICNAMELEN ((MAXVARLEN * 2) + 33) // STATIC's hidden name, with its bounds
extern int restorepointer;
extern unsigned short *frame, *outframe;
extern bool framecursor;
extern void closeframe(void);
extern void array_slice(unsigned char *tp);
extern void array_insert(unsigned char *tp);
extern void array_add(unsigned char *tp);
extern void array_set(unsigned char *tp);
extern int format_string(char *c, int n);

static inline CommandToken commandtbl_decode(const unsigned char *p)
{
    return ((CommandToken)(p[0] & 0x7f)) | ((CommandToken)(p[1] & 0x7f) << 7);
}

// The command token that p starts with, or CMD_NOTOKEN when p starts a name
// instead (a SUB call).  A one-letter name is followed by a zero, which
// commandtbl_decode reads as the token numbered by the letter: on RP2040 VGA a
// line "t" was DefineFont to the save and "a" a CSUB.  Scans that walk
// statements test with this, as the executor does before it decodes.
#define CMD_NOTOKEN ((CommandToken)0xFFFF)
static inline CommandToken commandtbl_at(const unsigned char *p)
{
    return (p[0] >= C_BASETOKEN && p[1] >= C_BASETOKEN) ? commandtbl_decode(p) : CMD_NOTOKEN;
}

#endif
/*  @endcond */
