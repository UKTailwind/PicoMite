/***********************************************************************************************************************
PicoMite MMBasic

* @file commands.c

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
/**
 * @file Commands.c
 * @author Geoff Graham, Peter Mather
 * @brief Source for standard MMBasic commands
 */
/**
 * @cond
 * The following section will be excluded from the documentation.
 */

#include "MMBasic_Includes.h"
#include "Hardware_Includes.h"
#include "TTF.h"
#include "Lpt.h"
#include "hardware/flash.h"
#include "hardware/dma.h"
#include "hardware/structs/watchdog.h"
#ifndef PICOMITEMIN
#include "re.h"
#endif
#if !defined(USBKEYBOARD) && !defined(PICOMITEBT)
#include "class/cdc/cdc_device.h"
#endif
#ifdef PICOMITE
#include "pico/multicore.h"
#endif
#if !defined(PICOMITEWEB) || defined(PICOMITEPICOCALC) || defined(PICOMITEWEBUSB)
#include "Turtle.h"
#endif
#define overlap (VRes % (FontTable[gui_font >> 4][1] * (gui_font & 0b1111)) ? 0 : 1)

/* Stride-aware array access macros for struct member arrays */
#define STRIDE_FLOAT(ptr, idx, stride) (*(MMFLOAT *)((char *)(ptr) + (idx) * (stride)))
#define STRIDE_INT(ptr, idx, stride) (*(long long int *)((char *)(ptr) + (idx) * (stride)))
#include <math.h>
void flist(int, int, int);
// void clearprog(void);
char *KeyInterrupt = NULL;
unsigned char *SaveNextDataLine = NULL;
#ifdef MMBASIC_FM
int fm_program_launched_from_fm = 0;
char fm_relaunch_status[STRINGSIZE] = {0}; // short FM status/error line; all writers are bound by sizeof()
int fm_relaunch_status_valid = 0;
int fm_suppress_error_output = 0;
char fm_last_launched_bas[FF_MAX_LFN] = {0};
char fm_error_file[FF_MAX_LFN] = {0};
int fm_error_line = 0;
int fm_error_char = 0;
int fm_error_location_valid = 0;
int fm_pending_edit_seek_valid = 0;
int fm_pending_edit_seek_line = 0;
int fm_pending_edit_seek_char = 0;
int fm_sanitize_next_console_input = 0;
#endif
void execute_one_command(unsigned char *p);
void ListNewLine(int *ListCnt, int all);
int printWrappedText(const char *text, int screenWidth, int listcnt, int all);
static void perf_print(const char *s, int *cnt);

static int VarNameLength(const unsigned char *name)
{
	int len = 0;
	while (len < MAXVARLEN && name[len] != 0)
		len++;
	return len;
}

static uint32_t VarNameHash(const unsigned char *name)
{
	uint32_t hash = FNV_offset_basis;
	for (int i = 0; i < MAXVARLEN && name[i] != 0; i++)
	{
		hash ^= name[i];
		hash *= FNV_prime;
	}
	return hash;
}

static int VarNamesEqual(const unsigned char *a, const unsigned char *b)
{
	int la = VarNameLength(a);
	int lb = VarNameLength(b);
	if (la != lb)
		return 0;
	return memcmp(a, b, la) == 0;
}

static void VarNameToC(char *dest, const unsigned char *name)
{
	int len = VarNameLength(name);
	if (len > MAXVARLEN)
		len = MAXVARLEN;
	memcpy(dest, name, len);
	dest[len] = 0;
}

static int IsActiveVariable(const struct s_vartbl *v)
{
#ifdef STRUCTENABLED
	return (v->type & (T_INT | T_STR | T_NBR | T_STRUCT)) != 0;
#else
	return (v->type & (T_INT | T_STR | T_NBR)) != 0;
#endif
}

static int PrintCollisionDomain(const char *domain_name, int start, int end, int slots, int local_domain, int *list_cnt)
{
	int groups = 0;
	char line[80];
	char namebuf[MAXVARLEN + 1];
	unsigned char *processed = (unsigned char *)GetTempMemory(slots);
	unsigned char **group_names = (unsigned char **)GetTempMemory((end - start) * sizeof(*group_names));

	memset(processed, 0, slots);

	for (int i = start; i < end; i++)
	{
		if (!IsActiveVariable(VREC(i)))
			continue;
		if (local_domain)
		{
			if (VREC(i)->level == 0)
				continue;
		}
		else
		{
			if (VREC(i)->level != 0)
				continue;
		}

		int bucket = (int)(VarNameHash(VREC(i)->name) % (uint32_t)slots);
		if (processed[bucket])
			continue;
		processed[bucket] = 1;

		int count = 0;
		for (int j = start; j < end; j++)
		{
			if (!IsActiveVariable(VREC(j)))
				continue;
			if (local_domain)
			{
				if (VREC(j)->level == 0)
					continue;
			}
			else
			{
				if (VREC(j)->level != 0)
					continue;
			}

			if ((int)(VarNameHash(VREC(j)->name) % (uint32_t)slots) != bucket)
				continue;

			int duplicate = 0;
			for (int k = 0; k < count; k++)
			{
				if (VarNamesEqual(group_names[k], VREC(j)->name))
				{
					duplicate = 1;
					break;
				}
			}
			if (!duplicate)
				group_names[count++] = VREC(j)->name;
		}

		if (count > 1)
		{
			groups++;
			snprintf(line, sizeof(line), "%s bucket %d:\r\n", domain_name, bucket);
			perf_print(line, list_cnt);
			for (int k = 0; k < count; k++)
			{
				VarNameToC(namebuf, group_names[k]);
				snprintf(line, sizeof(line), "  %s\r\n", namebuf);
				perf_print(line, list_cnt);
			}
		}
	}

	if (groups == 0)
	{
		snprintf(line, sizeof(line), "%s: none\r\n", domain_name);
		perf_print(line, list_cnt);
	}

	return groups;
}

char MMErrMsg[MAXERRMSG]; // the error message
volatile bool Keycomplete = false;
int keyselect = 0;
extern volatile unsigned int ScrewUpTimer;
int SaveNextData = 0;
#ifdef USE_THREADS
struct sa_data datastore_main[MAXRESTORE];
struct sa_data *datastore = datastore_main;
int RestoreLimit = MAXRESTORE;
#else
struct sa_data datastore[MAXRESTORE];
#endif
int restorepointer = 0;
uint64_t g_flag = 0;
/* USE_THREADS: these stacks are the running thread's own, and the names point at its arrays (Commands.h).  The main
   program's are the *_main arrays below, of the sizes they always were. */
#ifdef USE_THREADS
// stack to keep track of nested FOR/NEXT loops
struct s_forstack g_forstack_main[MAXFORLOOPS + 1];
struct s_forstack *g_forstack = g_forstack_main;
int ForLimit = MAXFORLOOPS;
int g_forindex;

// stack to keep track of nested DO/LOOP loops
struct s_dostack g_dostack_main[MAXDOLOOPS];
struct s_dostack *g_dostack = g_dostack_main;
int DoLimit = MAXDOLOOPS;
int g_doindex; // counts the number of nested DO/LOOP loops

// stack to keep track of GOSUBs, SUBs and FUNCTIONs; substack is the SUB/FUNCTION definition (its subfun[] token)
// each frame is running, NULL for a GOSUB: STATIC names its variable after the innermost one
unsigned char *gosubstack_main[MAXGOSUB], *errorstack_main[MAXGOSUB], *substack_main[MAXGOSUB];
unsigned char **gosubstack = gosubstack_main;
unsigned char **errorstack = errorstack_main;
unsigned char **substack = substack_main;
int GosubLimit = MAXGOSUB;
int gosubindex;
#else
// stack to keep track of nested FOR/NEXT loops
struct s_forstack g_forstack[MAXFORLOOPS + 1];
int g_forindex;

// stack to keep track of nested DO/LOOP loops
struct s_dostack g_dostack[MAXDOLOOPS];
int g_doindex; // counts the number of nested DO/LOOP loops

// stack to keep track of GOSUBs, SUBs and FUNCTIONs
unsigned char *gosubstack[MAXGOSUB];
unsigned char *errorstack[MAXGOSUB];
// the SUB/FUNCTION definition (its subfun[] token) each frame is running, NULL
// for a GOSUB: STATIC names its variable after the innermost one
unsigned char *substack[MAXGOSUB];
int gosubindex;
#endif

unsigned char g_DimUsed = false; // used to catch OPTION BASE after DIM has been used

#ifdef STRUCTENABLED
// Structure type definition table
struct s_structdef *g_structtbl[MAX_STRUCT_TYPES]; // Array of pointers, allocated per-type
int g_structcnt = 0;							   // Number of defined structure types
int g_StructArg = -1;							   // Struct index for pending DIM AS structtype (-1 if none)
int g_StructMemberType = 0;						   // Type of struct member being accessed (0 if not a member access)
int g_StructMemberOffset = 0;					   // Offset of member within struct (for EXTRACT/INSERT/SORT)
int g_StructMemberSize = 0;						   // Size of the member (for EXTRACT/INSERT/SORT)
int g_ExprStructType = -1;						   // Struct type index from expression evaluation (-1 if not a struct)
/* Forget the structure table WITHOUT freeing it.
 *
 * Each TYPE definition is a GetMemory() block, so InitHeap() takes them all
 * away underneath us: the heap and its page bitmap are wiped together and
 * these pointers are left dangling.  Freeing one after that is not a no-op
 * once something else has been allocated over those pages - FreeMemory's
 * PUSED check only saves us while the bitmap is still clear - and it hands
 * away memory that now belongs to somebody else.  That is precisely how the
 * IF jump table corrupted a TYPE definition (see IfTableForget).
 *
 * PrepareProgram's clear loop is safe today only because it runs before
 * anything re-allocates.  This removes the dependence on that ordering.
 * The five FreeMemorySafe() sites are ownership and are left alone: they
 * release real memory while the bitmap still describes it. */
void StructTableForget(void)
{
	for (int i = 0; i < MAX_STRUCT_TYPES; i++)
		g_structtbl[i] = NULL;
	g_structcnt = 0;
	g_StructArg = -1;
}
void MIPS16 StructTableFree(void) // (while the bitmap describes it)
{
	for (int i = 0; i < MAX_STRUCT_TYPES; i++)
		if (g_structtbl[i] != NULL)
			FreeMemorySafe((void **)&g_structtbl[i]);
	g_structcnt = 0;
}

#endif

int TraceOn; // used to track the state of TRON/TROFF
unsigned char *TraceBuff[TRACE_BUFF_SIZE];
int TraceBuffIndex;	 // used for listing the contents of the trace buffer
int OptionErrorSkip; // how to handle an error
int MMerrno;		 // the error number
int MMerrline;		 // the (1-based) program line of the last error, 0 if none/immediate/library - MM.ERRLINE
unsigned char cmdlinebuff[STRINGSIZE];
const unsigned int CaseOption = 0xffffffff; // used to store the case of the listed output

void __not_in_flash_func(cmd_null)(void)
{
	// do nothing (this is just a placeholder for commands that have no action)
}
/** @endcond */
/**
 * This command increments an integer or a float or concatenates two strings
 * @param a the integer, float or string to be changed
 * @param b OPTIONAL for integers and floats - defaults to 1. Otherwise the amount to increment the number or the string to concatenate
 */
#if LOWRAM
void MIPS16 cmd_inc(void)
{
#else
void MIPS16 __not_in_flash_func(cmd_inc)(void)
{
#endif
	unsigned char *p, *q;
	int vtype;
	getcsargs(&cmdline, 3);
	if (argc == 1)
	{
		p = findvar(argv[0], V_FIND);
		if (VREC(g_VarIndex)->type & T_CONST)
			StandardError(22);
		vtype = TypeMask(VREC(g_VarIndex)->type);
#ifdef STRUCTENABLED
		if (g_StructMemberType != 0)
			vtype = TypeMask(g_StructMemberType);
#endif
		if (vtype & T_STR)
			StandardError(6); // sanity check
		if (vtype & T_NBR)
			(*(MMFLOAT *)p) = (*(MMFLOAT *)p) + 1.0;
		else if (vtype & T_INT)
			*(long long int *)p = *(long long int *)p + 1;
		else
			SyntaxError();
		;
	}
	else
	{
		p = findvar(argv[0], V_FIND);
		if (VREC(g_VarIndex)->type & T_CONST)
			StandardError(22);
		vtype = TypeMask(VREC(g_VarIndex)->type);
#ifdef STRUCTENABLED
		if (g_StructMemberType != 0)
			vtype = TypeMask(g_StructMemberType);
#endif
		if (vtype & T_STR)
		{
			int size = VREC(g_VarIndex)->size;
#ifdef STRUCTENABLED
			if (g_StructMemberType & T_STR)
				size = g_StructMemberSize;
#endif
			unsigned char *was = StringKept(p, argv[2], E_END); // (the old value as it was before a FUNCTION, as in s$ = s$ + ...)
			q = getstring(argv[2]);
			if (*was + *q > size)
				error("String too long");
			Mstrcat(was, q);
			if (was != p)
				Mstrcpy(p, was);
		}
		else if (vtype & T_NBR)
		{
			MMFLOAT was = *(MMFLOAT *)p; // (first: a FUNCTION in the amount can change it)
			*(MMFLOAT *)p = was + getnumber(argv[2]);
		}
		else if (vtype & T_INT)
		{
			long long int was = *(long long int *)p;
			*(long long int *)p = was + getinteger(argv[2]);
		}
		else
			SyntaxError();
	}
}
// the PRINT command
#if defined(PICOMITEWEB) && !defined(rp2350)
// (in flash on the RP2040 WebMite, whose RAM is full: the list of live locals
// grew to hold every local OPTION LOCAL VARIABLES can allow)
void MIPS16 cmd_print(void)
#else
void MIPS16 __not_in_flash_func(cmd_print)(void)
#endif
{
	unsigned char *s, *p;
	unsigned char *ss;
	MMFLOAT f;
	long long int i64;
	int i, t, fnbr;
	int docrlf; // this is used to suppress the cr/lf if needed

/* The column PRINT keeps for TAB() and POS. A comma writes a tab character.
   On the console it is OPTION TAB's spaces (ConsoleTab), and on LPT1:. In a
   file or to a COM port it stays a tab, counted to the next 8-column stop as
   a terminal or a file viewer shows it (#37). */
#define ADV_CHARPOS(ch)                                        \
	do                                                         \
	{                                                          \
		if ((ch) == '\r' || (ch) == '\n')                      \
		{                                                      \
			charpos = 1;                                       \
		}                                                      \
		else if ((ch) == '\t')                                 \
		{                                                      \
			charpos += tabs - (charpos - 1) % tabs;            \
		}                                                      \
		else                                                   \
		{                                                      \
			charpos++;                                         \
		}                                                      \
	} while (0)

#define ADV_CHUNK(ptr, len)                         \
	do                                              \
	{                                               \
		for (int adv_i = 0; adv_i < (len); adv_i++) \
			ADV_CHARPOS((ptr)[adv_i]);              \
	} while (0)

	getargs(&cmdline, (MAX_ARG_COUNT * 2) - 1, (unsigned char *)";,"); // this is a macro and must be the first executable stmt

	//    s = 0; *s = 56;											    // for testing the exception handler

	docrlf = true;
	int charpos = MMCharPos; // Track current column for TAB() function
	int conpos = MMCharPos;	 // the console's column, put back after a PRINT to a file or COM port

	if (argc > 0 && *argv[0] == '#')
	{ // check if the first arg is a file number
		argv[0]++;
		// the word GPS, as text or a symbol (see Symbols.h): not any name that starts with G (issue #107)
		unsigned char *gp = checkstring(argv[0], (unsigned char *)"GPS");
		if (gp != NULL && *gp == 0)
		{
			if (!GPSchannel && !(PinDef[Option.GPSTX].mode & UART0TX || PinDef[Option.GPSTX].mode & UART1TX))
				error("GPS not activated"); // (neither OPEN ... AS GPS nor OPTION GPS: issue 41)
			if (argc != 3)
				error("Only a single string parameter allowed");
			p = argv[2];
			t = T_NOTYPE;
			p = evaluate(p, &f, &i64, &s, &t, true); // get the value and type of the argument
			ss = (unsigned char *)s;
			if (!(t & T_STR))
				error("Only a single string parameter allowed");
			int i, xsum = 0;
			if (ss[1] != '$' || ss[ss[0]] != '*')
				error("GPS command must start with dollar and end with star");
			for (i = 1; i <= ss[0]; i++)
			{
				GPSPutchar(s[i]);
				if (s[i] == '$')
					xsum = 0; // the checksum covers the characters between $ and *
				else if (s[i] != '*')
					xsum ^= s[i];
			}
			i = xsum / 16;
			i = i + '0';
			if (i > '9')
				i = i - '0' - 10 + 'A'; // (a digit of 10-15: A-F - issue 40)
			GPSPutchar(i);
			i = xsum % 16;
			i = i + '0';
			if (i > '9')
				i = i - '0' - 10 + 'A'; // (a digit of 10-15: A-F - issue 40)
			GPSPutchar(i);
			GPSPutchar(13);
			GPSPutchar(10);
			return;
		}
		else
		{
			fnbr = getinteger(argv[0]); // get the number
			i = 1;
			if (argc >= 2 && *argv[1] == ',')
				i = 2; // and set the next argument to be looked at
		}
	}
	else
	{
		fnbr = 0; // no file number so default to the standard output
		i = 0;
	}
	/* A file or COM port has a column of its own (#38): TAB() and POS in its
	   items count from it, and the console's column is left as it was. */
	int filecol = (fnbr >= 1 && fnbr <= MAXOPENFILES);
	int tabs = ConsoleTabs();
	if (filecol)
	{
		charpos = FileCharPos[fnbr];
		tabs = 8;
#ifdef LOADER
		if (fnbr == LptFnbr)
			tabs = TabStop();
#endif
	}

	// Get initial buffer for accumulating output
	unsigned char *outbuf = GetTempMemory(STRINGSIZE);
	unsigned char *bufptr = outbuf;
	int bufsize = STRINGSIZE;
	int used = 0;

	for (; i < argc; i++)
	{ // step through the arguments
		if (*argv[i] == ',')
		{
			// Check if we need more space for a tab
			if (used + 1 >= bufsize)
			{
				// Need to expand buffer
				unsigned char *newbuf = GetTempMemory(bufsize + STRINGSIZE);
				memcpy(newbuf, outbuf, used);
				ClearSpecificTempMemory(outbuf);
				outbuf = newbuf;
				bufptr = outbuf + used;
				bufsize += STRINGSIZE;
			}
			*bufptr++ = '\t';
			used++;
			ADV_CHARPOS('\t');
			docrlf = false; // a trailing comma should suppress CR/LF
		}
		else if (*argv[i] == ';')
		{
			docrlf = false; // other than suppress cr/lf do nothing for a semicolon
		}
		else
		{ // we have a normal expression
			p = argv[i];
			while (*p)
			{
				t = T_NOTYPE;
				MMCharPos = charpos;					 // Ensure TAB() sees the current column before evaluation
				p = evaluate(p, &f, &i64, &s, &t, true); // get the value and type of the argument
				if (t & T_NBR)
				{
					*inpbuf = ' ';																				   // preload a space
					FloatToStr((char *)inpbuf + ((f >= 0) ? 1 : 0), f, 0, STR_AUTO_PRECISION, (unsigned char)' '); // if positive output a space instead of the sign
					int len = strlen((char *)inpbuf);

					// Check if we need more space
					while (used + len >= bufsize)
					{
						unsigned char *newbuf = GetTempMemory(bufsize + STRINGSIZE);
						memcpy(newbuf, outbuf, used);
						ClearSpecificTempMemory(outbuf);
						outbuf = newbuf;
						bufptr = outbuf + used;
						bufsize += STRINGSIZE;
					}

					strcpy((char *)bufptr, (char *)inpbuf);
					bufptr += len;
					used += len;
					charpos += len; // (no tab or new line in a number)
				}
				else if (t & T_INT)
				{
					*inpbuf = ' ';											  // preload a space
					IntToStr((char *)inpbuf + ((i64 >= 0) ? 1 : 0), i64, 10); // if positive output a space instead of the sign
					int len = strlen((char *)inpbuf);

					// Check if we need more space
					while (used + len >= bufsize)
					{
						unsigned char *newbuf = GetTempMemory(bufsize + STRINGSIZE);
						memcpy(newbuf, outbuf, used);
						ClearSpecificTempMemory(outbuf);
						outbuf = newbuf;
						bufptr = outbuf + used;
						bufsize += STRINGSIZE;
					}

					strcpy((char *)bufptr, (char *)inpbuf);
					bufptr += len;
					used += len;
					charpos += len; // (no tab or new line in a number)
				}
				else if (t & T_STR)
				{
					// s is already a MMBasic string, need to extract the C string part
					unsigned char *cstr = s + 1; // Skip length byte
					int len = *s;				 // Get length from MMBasic string

					// Check if we need more space
					while (used + len >= bufsize)
					{
						unsigned char *newbuf = GetTempMemory(bufsize + STRINGSIZE);
						memcpy(newbuf, outbuf, used);
						ClearSpecificTempMemory(outbuf);
						outbuf = newbuf;
						bufptr = outbuf + used;
						bufsize += STRINGSIZE;
					}

					memcpy(bufptr, cstr, len);
					bufptr += len;
					used += len;
					ADV_CHUNK(cstr, len);
				}
				else
					error("Attempt to print reserved word");
			}
			docrlf = true;
		}
	}

	if (docrlf)
	{
		// Check if we need more space for cr/lf
		if (used + 2 >= bufsize)
		{
			unsigned char *newbuf = GetTempMemory(bufsize + STRINGSIZE);
			memcpy(newbuf, outbuf, used);
			ClearSpecificTempMemory(outbuf);
			outbuf = newbuf;
			bufptr = outbuf + used;
			bufsize += STRINGSIZE;
		}
		*bufptr++ = '\r';
		used++;
		ADV_CHARPOS('\r');
#ifdef USBKEYBOARD
		// For USB CDC host ports (COM3-COM6), send only CR, not CRLF
		if (!(fnbr >= 1 && fnbr <= MAXOPENFILES && FileTable[fnbr].com >= 3 && FileTable[fnbr].com <= 6))
#endif
		{
			*bufptr++ = '\n';
			used++;
			ADV_CHARPOS('\n');
		}
	}
#ifndef PICOMITEMIN /* (no room there) */
	else if (!filecol && (i = ConsoleTabs()) != tabs)
	{ // a function in an argument has changed the font: the commas are put out with this one
		tabs = i;
		charpos = conpos;
		ADV_CHUNK(outbuf, used);
	}
#endif

	// Null terminate the C string
	*bufptr = '\0';

	// Output the buffer - don't null terminate, use explicit lengths
	if (used <= 255)
	{
		// Simple case: fits in a single MMBasic string
		unsigned char *mmstr = GetTempStrMemory();
		mmstr[0] = used;
		memcpy(mmstr + 1, outbuf, used);
		MMfputs(mmstr, fnbr);
	}
	else
	{
		// Need to output in chunks of maximum 255 bytes
		int offset = 0;
		unsigned char *mmstr = GetTempStrMemory();
		while (offset < used)
		{
			int chunklen = (used - offset > 255) ? 255 : (used - offset);
			mmstr[0] = chunklen;
			memcpy(mmstr + 1, outbuf + offset, chunklen);
			MMfputs(mmstr, fnbr);
			offset += chunklen;
		}
	}
	if (PrintPixelMode != 0)
		SSPrintString("\033[m");
	PrintPixelMode = 0;
	if (filecol)
	{ // the file's column waits for its next PRINT; the console's is restored
		FileCharPos[fnbr] = charpos;
		MMCharPos = conpos;
	}
	else
		MMCharPos = charpos; // Final column state after buffered output

#undef ADV_CHUNK
#undef ADV_CHARPOS
}
void cmd_arrayset(void)
{
	array_set(cmdline);
}
void array_set(unsigned char *tp)
{
	MMFLOAT f;
	long long int i64;
	unsigned char *s;
#ifdef rp2350
	int dims[MAXDIM] = {0};
#else
	short dims[MAXDIM] = {0};
#endif
	int i, t, copy, card1 = 1;
	unsigned char size = 0;
	MMFLOAT *a1float = NULL;
	int64_t *a1int = NULL;
	unsigned char *a1str = NULL;
	int s1; // stride for numeric arrays
	getcsargs(&tp, 3);
	if (!(argc == 3))
		StandardError(2);
	findvar(argv[2], V_FIND | V_EMPTY_OK | V_NOFIND_ERR);
	t = VREC(g_VarIndex)->type;
	evaluate(argv[0], &f, &i64, &s, &t, false);
	if (t & T_STR)
	{
		unsigned char *was = GetTempStrMemory(); // (a copy: it can be an element of the array)
		Mstrcpy(was, s);
		s = was;
		card1 = parsestringarray(argv[2], &a1str, 2, 0, dims, true, &size);
		if (*s > size)
			error("String too long");
		copy = (int)size + 1;
		memset(a1str, 0, copy * card1);
		if (*s)
		{
			for (i = 0; i < card1; i++)
			{
				Mstrcpy(&a1str[i * copy], s);
			}
		}
	}
	else
	{
		card1 = parsenumberarray(argv[2], &a1float, &a1int, 2, 0, dims, true, &s1);
		if (t & T_STR)
			SyntaxError();
		;

		if (a1float != NULL)
		{
			for (i = 0; i < card1; i++)
				STRIDE_FLOAT(a1float, i, s1) = ((t & T_INT) ? (MMFLOAT)i64 : f);
		}
		else
		{
			for (i = 0; i < card1; i++)
				STRIDE_INT(a1int, i, s1) = ((t & T_INT) ? i64 : FloatToInt64(f));
		}
	}
}
void cmd_add(void)
{
	array_add(cmdline);
}

void array_add(unsigned char *tp)
{
	MMFLOAT f;
	long long int i64;
	unsigned char *s;
#ifdef rp2350
	int dims[MAXDIM] = {0};
#else
	short dims[MAXDIM] = {0};
#endif
	int i, t, card1 = 1, card2 = 1;
	MMFLOAT *a1float = NULL, *a2float = NULL, scale;
	int64_t *a1int = NULL, *a2int = NULL;
	unsigned char *a1str = NULL, *a2str = NULL;
	int s1, s2;
	getcsargs(&tp, 5);
	if (!(argc == 5))
		StandardError(2);
	findvar(argv[0], V_FIND | V_EMPTY_OK | V_NOFIND_ERR);
	t = VREC(g_VarIndex)->type;
	if (t & T_STR)
	{
		unsigned char size = 0, size2 = 0;
		unsigned char *toadd;
		card1 = parsestringarray(argv[0], &a1str, 1, 0, dims, false, &size);
		evaluate(argv[2], &f, &i64, &s, &t, false);
		if (!(t & T_STR))
			SyntaxError();
		;
		toadd = GetTempStrMemory(); // (evaluated once: a function with an effect of its own was called twice;
		Mstrcpy(toadd, s);			// a copy, as it can be an element of the array written to)
		card2 = parsestringarray(argv[4], &a2str, 3, 0, dims, true, &size2);
		if (card1 != card2)
			StandardError(16);
		unsigned char *buff = GetTempStrMemory(); // this will last for the life of the command
		int copy = size + 1;
		int copy2 = size2 + 1;
		for (i = 0; i < card1; i++)
		{
			unsigned char *sarg1 = a1str + i * copy;
			unsigned char *sarg2 = a2str + i * copy2;
			if (*sarg1 + *toadd > size2)
				error("String too long");
			Mstrcpy(buff, sarg1);
			Mstrcat(buff, toadd);
			Mstrcpy(sarg2, buff);
		}
	}
	else
	{
		card1 = parsenumberarray(argv[0], &a1float, &a1int, 1, 0, dims, false, &s1);
		evaluate(argv[2], &f, &i64, &s, &t, false);
		if (t & T_STR)
			SyntaxError();
		;
		scale = (t & T_INT) ? (MMFLOAT)i64 : f; // (evaluated once, as above)
		card2 = parsenumberarray(argv[4], &a2float, &a2int, 3, 0, dims, true, &s2);
		if (card1 != card2)
			StandardError(16);
		if (scale != 0.0)
		{
			if (a2float != NULL && a1float != NULL)
			{
				for (i = 0; i < card1; i++)
					STRIDE_FLOAT(a2float, i, s2) = ((t & T_INT) ? (MMFLOAT)i64 : f) + STRIDE_FLOAT(a1float, i, s1);
			}
			else if (a2float != NULL && a1float == NULL)
			{
				for (i = 0; i < card1; i++)
					STRIDE_FLOAT(a2float, i, s2) = ((t & T_INT) ? (MMFLOAT)i64 : f) + ((MMFLOAT)STRIDE_INT(a1int, i, s1));
			}
			else if (a2float == NULL && a1float != NULL)
			{
				for (i = 0; i < card1; i++)
					STRIDE_INT(a2int, i, s2) = FloatToInt64(((t & T_INT) ? (MMFLOAT)i64 : f) + STRIDE_FLOAT(a1float, i, s1));
			}
			else
			{
				for (i = 0; i < card1; i++)
					STRIDE_INT(a2int, i, s2) = ((t & T_INT) ? i64 : FloatToInt64(f)) + STRIDE_INT(a1int, i, s1);
			}
		}
		else
		{
			if (a2float != NULL && a1float != NULL)
			{
				for (i = 0; i < card1; i++)
					STRIDE_FLOAT(a2float, i, s2) = STRIDE_FLOAT(a1float, i, s1);
			}
			else if (a2float != NULL && a1float == NULL)
			{
				for (i = 0; i < card1; i++)
					STRIDE_FLOAT(a2float, i, s2) = ((MMFLOAT)STRIDE_INT(a1int, i, s1));
			}
			else if (a2float == NULL && a1float != NULL)
			{
				for (i = 0; i < card1; i++)
					STRIDE_INT(a2int, i, s2) = FloatToInt64(STRIDE_FLOAT(a1float, i, s1));
			}
			else
			{
				for (i = 0; i < card1; i++)
					STRIDE_INT(a2int, i, s2) = STRIDE_INT(a1int, i, s1);
			}
		}
	}
}
void cmd_insert(void)
{
	array_insert(cmdline);
}
void array_insert(unsigned char *tp)
{
	int i, j, t, start, increment, dim[MAXDIM], pos[MAXDIM], off[MAXDIM], dimcount = 0, target = -1;
	int64_t *a1int = NULL, *a2int = NULL;
	MMFLOAT *a1float = NULL, *a2float = NULL;
	unsigned char *a1str = NULL, *a2str = NULL;
	unsigned char size = 0, size2 = 0;
#ifdef rp2350
	int dims[MAXDIM] = {0};
#else
	short dims[MAXDIM] = {0};
#endif
	getcsargs(&tp, 15);
	if (argc < 7)
		StandardError(2);
	findvar(argv[0], V_FIND | V_EMPTY_OK | V_NOFIND_ERR);
	t = VREC(g_VarIndex)->type;
	if (t & T_STR)
	{
		parsestringarray(argv[0], &a1str, 1, 0, dims, false, &size);
	}
	else
	{
		parsenumberarray(argv[0], &a1float, &a1int, 1, 0, dims, false, NULL);
	}
	if (!DimIsRealArray(dims[1]))
		error("Argument 1 must be a 2D or more array");
	for (i = 0; i < MAXDIM; i++)
	{
		if (DimIsRealArray(dims[i]))
		{
			dimcount++;
			dim[i] = DimUpper(dims[i]) - g_OptionBase;
		}
		else
			dim[i] = 0;
	}
	if (((argc - 1) / 2 - 1) != dimcount)
		StandardError(2);
	for (i = 0; i < dimcount; i++)
	{
		if (*argv[i * 2 + 2])
			pos[i] = getint(argv[i * 2 + 2], g_OptionBase, dim[i] + g_OptionBase) - g_OptionBase;
		else
		{
			if (target != -1)
				error("Only one index can be omitted");
			target = i;
			pos[i] = 1;
		}
	}
	if (t & T_STR)
	{
		parsestringarray(argv[i * 2 + 2], &a2str, i + 2, 1, dims, true, &size2); // argv[i * 2 + 2] is argument i + 2
	}
	else
	{
		parsenumberarray(argv[i * 2 + 2], &a2float, &a2int, i + 2, 1, dims, true, NULL);
	}
	if (target == -1)
		error("One index must be omitted"); // the omitted one is the dimension inserted into
	if (dim[target] + g_OptionBase != DimUpper(dims[0]))
		error("Size mismatch between insert and target array");
	if (size != size2)
		error("String arrays differ in string length");
	i = dimcount - 1;
	while (i >= 0)
	{
		off[i] = 1;
		for (j = 0; j < i; j++)
			off[i] *= (dim[j] + 1);
		i--;
	}
	start = 1;
	for (i = 0; i < dimcount; i++)
	{
		start += (pos[i] * off[i]);
	}
	start--;
	increment = off[target];
	start -= increment;
	if (t & T_STR)
	{
		int copy = (int)size + 1;
		for (i = 0; i <= dim[target]; i++)
		{
			unsigned char *p = a2str + i * copy;
			unsigned char *q = &a1str[(start + i * increment) * copy];
			memcpy(q, p, copy);
		}
	}
	else
	{
		for (i = 0; i <= dim[target]; i++) // the types may differ: convert, as LET does
		{
			int k = start + i * increment;
			if (a1float != NULL && a2float != NULL)
				a1float[k] = a2float[i];
			else if (a1float != NULL)
				a1float[k] = (MMFLOAT)a2int[i];
			else if (a2float != NULL)
				a1int[k] = FloatToInt64(a2float[i]);
			else
				a1int[k] = a2int[i];
		}
	}
	return;
}
void cmd_slice(void)
{
	array_slice(cmdline);
}
void array_slice(unsigned char *tp)
{
	int i, j, t, start, increment, dim[MAXDIM], pos[MAXDIM], off[MAXDIM], dimcount = 0, target = -1, toarray = 0;
	int64_t *a1int = NULL, *a2int = NULL;
	MMFLOAT *a1float = NULL, *a2float = NULL;
	unsigned char *a1str = NULL, *a2str = NULL;
	unsigned char size = 0, size2 = 0;
#ifdef rp2350
	int dims[MAXDIM] = {0};
#else
	short dims[MAXDIM] = {0};
#endif
	getcsargs(&tp, 15);
	if (argc < 7)
		StandardError(2);
	findvar(argv[0], V_FIND | V_EMPTY_OK | V_NOFIND_ERR);
	t = VREC(g_VarIndex)->type;
	if (t & T_STR)
	{
		parsestringarray(argv[0], &a1str, 1, 0, dims, false, &size);
	}
	else
	{
		parsenumberarray(argv[0], &a1float, &a1int, 1, 0, dims, false, NULL);
	}
	if (!DimIsRealArray(dims[1]))
		error("Argument 1 must be a 2D or more array");
	for (i = 0; i < MAXDIM; i++)
	{
		if (DimIsRealArray(dims[i]))
		{
			dimcount++;
			dim[i] = DimUpper(dims[i]) - g_OptionBase;
		}
		else
			dim[i] = 0;
	}
	if (((argc - 1) / 2 - 1) != dimcount)
		StandardError(2);
	for (i = 0; i < dimcount; i++)
	{
		if (*argv[i * 2 + 2])
			pos[i] = getint(argv[i * 2 + 2], g_OptionBase, dim[i] + g_OptionBase) - g_OptionBase;
		else
		{
			if (target != -1)
				error("Only one index can be omitted");
			target = i;
			pos[i] = 1;
		}
	}
	if (target == -1)
		error("One index must be omitted"); // the omitted one is the dimension sliced
	if (t & T_STR)
	{
		toarray = parsestringarray(argv[i * 2 + 2], &a2str, i + 2, 1, dims, true, &size2) - 1; // argument i + 2
	}
	else
	{
		toarray = parsenumberarray(argv[i * 2 + 2], &a2float, &a2int, i + 2, 1, dims, true, NULL) - 1;
	}
	if (dim[target] != toarray)
		error("Size mismatch between slice and target array");
	if (size != size2)
		error("String arrays differ in string length");
	i = dimcount - 1;
	while (i >= 0)
	{
		off[i] = 1;
		for (j = 0; j < i; j++)
			off[i] *= (dim[j] + 1);
		i--;
	}
	start = 1;
	for (i = 0; i < dimcount; i++)
	{
		start += (pos[i] * off[i]);
	}
	start--;
	increment = off[target];
	start -= increment;
	if (t & T_STR)
	{
		int copy = (int)size + 1; // allow for the length character of the string
		for (i = 0; i <= dim[target]; i++)
		{
			unsigned char *p = a2str + i * copy;
			unsigned char *q = &a1str[(start + i * increment) * copy];
			memcpy(p, q, copy);
		}
	}
	else
	{
		for (i = 0; i <= dim[target]; i++) // the types may differ: convert, as LET does
		{
			int k = start + i * increment;
			if (a1float != NULL && a2float != NULL)
				a2float[i] = a1float[k];
			else if (a1float != NULL)
				a2int[i] = FloatToInt64(a1float[k]);
			else if (a2float != NULL)
				a2float[i] = (MMFLOAT)a1int[k];
			else
				a2int[i] = a1int[k];
		}
	}
	return;
}

// Whole-array assignment:  a() = b()
// Called from cmd_let when the left hand side ends in empty parentheses.
// Both sides must be existing whole arrays of exactly the same type (and,
// for strings, the same element LENGTH) holding exactly the same total
// number of elements; shape is not compared, so a 2x3 array can fill a
// 6 element one.  Every legal copy is then a single memcpy.
// Kept out of RAM: cmd_let itself is RAM-resident and only pays for the
// two-character detect.  noinline is essential where RAM is the scarce
// resource - as a static with a single caller GCC would otherwise inline
// the whole body back into RAM-resident cmd_let (measured: +660 bytes of
// RAM on VGAUSB).  The RP2040 non-VGA variants (PICO/PICOMIN/PICOUSB) have
// RAM to spare but tight flash, so there inlining is preferred.
#if defined(rp2350)
static void __attribute__((noinline)) cmd_let_arraycopy(unsigned char *p_equals)
#elif LOWRAM
static void MIPS16 __attribute__((noinline)) cmd_let_arraycopy(unsigned char *p_equals)
#else
static void MIPS16 cmd_let_arraycopy(unsigned char *p_equals)
#endif
{
	void *dst, *src;
	int dstidx, srcidx, dstcount, srccount, esize, d;
	unsigned char *p, *rhs;

	// the destination must be an existing whole array.  V_NOFIND_ERR is
	// essential: plain V_FIND would auto-create an undeclared a() as a
	// half-formed parameter-list stub (dims[0] = -1)
	dst = findvar(cmdline, V_FIND | V_NOFIND_ERR | V_EMPTY_OK);
#ifdef STRUCTENABLED
	if (g_StructMemberType != 0)
		StandardError(47); // struct member arrays not supported
#endif
	if (!emptyarray)
		SyntaxError();
	dstidx = g_VarIndex;
	if (VREC(dstidx)->type & T_CONST)
		StandardError(22); // cannot change a constant

	// the source: a whole array, or a call of an array-returning function
	p = p_equals + 1; // step over the equals sign
	skipspace(p);
	rhs = p;
	if (!isnamestartsym(*p))
		error("Expected an array");

	// same resolution order as getvalue: a name followed by '(' that is in
	// the sub/fun table is a function call, anything else is a variable
	int fidx = -1;
	{
		unsigned char *tq = issymbol(*p) ? p + symbolsize(*p) : p + 1;
		while (isnamechar(*tq))
			tq++;
		if (*tq == '$' || *tq == '%' || *tq == '!')
			tq++;
		if (*tq == '(')
			fidx = FindSubFun(p, 1);
	}
	int srctype, srcsize = 0;
	if (fidx >= 0)
	{
		// array function: run it and take the temp-memory result.  calling
		// DefinedSubFun directly (not via evaluate) is what makes this the
		// one legal context for an array function
		MMFLOAT f;
		long long int i64;
		unsigned char *s = NULL;
		int t = T_NOTYPE;
		g_FunReturnArrayCount = -1; // sanction an array return (see FunArrayReturn)
		DefinedSubFun(true, p, fidx, &f, &i64, &s, &t);
		if (g_FunReturnArrayCount <= 0)
			error("Expected an array");
		srccount = g_FunReturnArrayCount;
		g_FunReturnArrayCount = 0;
		src = s;
		srctype = t; // always T_INT or T_NBR
	}
	else
	{
		src = findvar(p, V_FIND | V_NOFIND_ERR | V_EMPTY_OK);
#ifdef STRUCTENABLED
		if (g_StructMemberType != 0)
			StandardError(47);
#endif
		if (!emptyarray)
			error("Expected an array");
		srcidx = g_VarIndex;
		srctype = VREC(srcidx)->type;
		srcsize = VREC(srcidx)->size;
		srccount = 1;
		for (d = 0; d < MAXDIM && !DimIsEnd(RAW_DIM((*VREC(srcidx)), d)); d++)
			srccount *= DimElements(RAW_DIM((*VREC(srcidx)), d));
	}

	// element types must match exactly (no int/float conversion)
	if (TypeMask(VREC(dstidx)->type) != TypeMask(srctype))
		error("Incompatible type");
	if (VREC(dstidx)->type & T_STR)
	{
		// string element LENGTH must also match so the layouts are identical
		if (VREC(dstidx)->size != srcsize)
			StandardError(14); // string length
		esize = VREC(dstidx)->size + 1;
	}
#ifdef STRUCTENABLED
	else if (VREC(dstidx)->type & T_STRUCT)
	{
		// for structure arrays the size field holds the structure type index
		if (VREC(dstidx)->size != srcsize)
			error("Structure types must match");
		esize = g_structtbl[(int)VREC(dstidx)->size]->total_size;
	}
#endif
	else
		esize = 8; // MMFLOAT and long long int are both 8 bytes

	// exact total element counts only; DimElements() handles OPTION BASE
	dstcount = 1;
	for (d = 0; d < MAXDIM && !DimIsEnd(RAW_DIM((*VREC(dstidx)), d)); d++)
		dstcount *= DimElements(RAW_DIM((*VREC(dstidx)), d));
	if (dstcount != srccount)
		StandardError(16); // array size mismatch

	// dst == src happens with a() = a() and with a byref parameter
	// aliasing its caller's array; partial overlap is impossible because
	// heap allocations are distinct blocks
	if (dst != src)
		memcpy(dst, src, (size_t)dstcount * esize);
	checkend(skipvar(rhs, false));
}

// the LET command
// because the LET is implied (ie, line does not have a recognisable command)
// it ends up as the place where mistyped commands are discovered.  This is why
// the error message is "Unknown command"
#if defined(rp2350)
void __not_in_flash_func(cmd_let)(void)
#else
void MIPS16 __not_in_flash_func(cmd_let)(void)
#endif
{
	int t, size;
	MMFLOAT f;
	long long int i64;
	unsigned char *s;
	unsigned char *p1, *p2;
	int vartype; // effective type (may differ for struct members)

	// the equals sign must follow the variable: skipvar() steps over its indices (a comparison
	// inside them is the same token, so the first '=' in the line is no use - issue #101)
	p1 = skipvar(cmdline, true);
	skipspace(p1);
	if (tokenfunction(*p1) != op_equal)
	{ // the errors as before: no '=' at all is an unknown command, then skipvar's own, then syntax
		p1 = cmdline;
		while (*p1 && tokenfunction(*p1) != op_equal)
			p1++;
		if (!*p1)
			StandardError(36);
		skipvar(cmdline, false);
		SyntaxError();
	}

	// whole-array assignment (eg, a() = b()) is handled out of line.
	// detect it with an O(1) backward peek from the equals sign: only
	// empty parentheses can put '(' adjacent to ')'.  the brackets must be
	// adjacent - the tokeniser already strips spaces before '(' and a
	// space between the brackets is left to fail as before
	// no bounds guards needed: the bytes before cmdline are the command
	// token pair, both >= C_BASETOKEN, so they can never match ' ' ')' '('
	{
		unsigned char *q = p1;
		while (*(q - 1) == ' ')
			q--; // spaces between ')' and '=' are common
		if (*(q - 1) == ')' && *(q - 2) == '(')
		{
			cmd_let_arraycopy(p1);
			return;
		}
	}

	// create the variable and get the length if it is a string
	p2 = findvar(cmdline, V_FIND);
	size = VREC(g_VarIndex)->size;
	if (VREC(g_VarIndex)->type & T_CONST)
		StandardError(22);

#ifdef STRUCTENABLED
	// For struct member access, use the member type instead of the base variable type
	if (g_StructMemberType != 0)
	{
		vartype = g_StructMemberType;
		// For string members, use the size set by ResolveStructMember
		if (vartype & T_STR)
		{
			size = g_StructMemberSize;
		}
	}
	else
	{
		vartype = VREC(g_VarIndex)->type;
	}
#else
	vartype = VREC(g_VarIndex)->type;
#endif

	// step over the equals sign, evaluate the rest of the command and save in the variable
	p1++;
	if (vartype & T_STR)
	{
		t = T_STR;
		p1 = evaluate(p1, &f, &i64, &s, &t, false);
		if (*s > size)
			error("String too long");
		Mstrcpy(p2, s);
	}
	else if (vartype & T_NBR)
	{
		t = T_NBR;
		p1 = evaluate(p1, &f, &i64, &s, &t, false);
		if (t & T_NBR)
			(*(MMFLOAT *)p2) = f;
		else
			(*(MMFLOAT *)p2) = (MMFLOAT)i64;
	}
#ifdef STRUCTENABLED
	else if (vartype & T_STRUCT)
	{
		// Struct assignment - evaluate the right side and copy struct data
		// Save destination info BEFORE evaluate changes g_VarIndex
		// a nested member (a.inner = ...) has its own type; a whole variable has the base's
		int dest_struct_idx = (g_StructMemberType & T_STRUCT) ? g_StructMemberSize : (int)VREC(g_VarIndex)->size;
		int dest_struct_size = g_structtbl[dest_struct_idx]->total_size;

		t = T_NOTYPE; // Let evaluate determine the actual type
		p1 = evaluate(p1, &f, &i64, &s, &t, false);

		// Check that RHS is a struct
		if (!(t & T_STRUCT))
		{
			error("Expected a structure value");
		}

		// Validate struct types match (g_ExprStructType set by getvalue or function return)
		if (g_ExprStructType >= 0 && g_ExprStructType != dest_struct_idx)
		{
			error("Structure types must match");
		}

		if (s != NULL)
		{
			if (dest_struct_idx >= 0 && dest_struct_idx < g_structcnt)
			{
				memcpy(p2, s, dest_struct_size);
			}
			else
			{
				error("Invalid struct type");
			}
		}
		else
		{
			error("No struct value");
		}
	}
#endif
	else
	{
		t = T_INT;
		p1 = evaluate(p1, &f, &i64, &s, &t, false);
		if (t & T_INT)
			(*(long long int *)p2) = i64;
		else
			(*(long long int *)p2) = FloatToInt64(f);
	}
	checkend(p1);
}

#ifdef CALCPROMPT
// Implied CALC: evaluate a bare expression typed at the console prompt and print the result.
// Numeric result is stored in MM.ANSWER for reuse (e.g.  MM.ANSWER * 2).
void cmd_calc(void)
{
	MMFLOAT f;
	long long int i64;
	unsigned char *s;
	int t = T_NOTYPE;
	char buf[STRINGSIZE];

	evaluate(cmdline, &f, &i64, &s, &t, false);

	if (t & (T_NBR | T_INT))
	{
		MMFLOAT *ap = (MMFLOAT *)findvar((unsigned char *)"MM.ANSWER", V_NOFIND_NULL);
		if (!ap)
			ap = (MMFLOAT *)findvar((unsigned char *)"MM.ANSWER", V_FIND | V_DIM_VAR | T_NBR | T_IMPLIED);
		if (t & T_NBR)
		{
			*ap = f;
			buf[0] = ' ';
			FloatToStr(buf + (f >= 0 ? 1 : 0), f, 0, STR_AUTO_PRECISION, ' ');
		}
		else
		{
			*ap = (MMFLOAT)i64;
			buf[0] = ' ';
			IntToStr(buf + (i64 >= 0 ? 1 : 0), i64, 10);
		}
		MMPrintString(buf);
		MMPrintString("\r\n");
	}
	else if (t & T_STR)
	{
		int len = *s;
		memcpy(buf, s + 1, len);
		buf[len] = '\0';
		MMPrintString(buf);
		MMPrintString("\r\n");
	}
}
#endif

/**
 * @cond
 * The following section will be excluded from the documentation.
 */
int MIPS16 as_strcmpi(const char *s1, const char *s2)
{
	const unsigned char *p1 = (const unsigned char *)s1;
	const unsigned char *p2 = (const unsigned char *)s2;
	unsigned char c1, c2;

	if (p1 == p2)
		return 0;

	do
	{
		c1 = tolower(*p1++);
		c2 = tolower(*p2++);
		if (c1 == '\0')
			break;
	} while (c1 == c2);

	return c1 - c2;
}
void MIPS16 sortStrings(char **arr, int n)
{
	char temp[STRINGSIZE];
	int i, j;
	// Sorting strings using bubble sort
	for (j = 0; j < n - 1; j++)
	{
		for (i = j + 1; i < n; i++)
		{
			if (as_strcmpi(arr[j], arr[i]) > 0)
			{
				strcpy(temp, arr[j]);
				strcpy(arr[j], arr[i]);
				strcpy(arr[i], temp);
			}
		}
	}
}
// Read one file line character-by-character and display it with word-wrap.
// Handles lines of any length without a large buffer or error() calls.
// Tab characters are expanded to spaces. Empty lines produce no output,
// matching the behaviour of printWrappedText("", ...).
// Returns updated listcnt.
static int file_display_line(int fnbr, int screenWidth, int listcnt, int all)
{
	char seg[STRINGSIZE]; // holds at most screenWidth (<=255) chars + NUL
	int seg_len = 0;

	for (;;)
	{
		// Fill the segment buffer up to screenWidth chars or end of line.
		bool eol = false;
		while (seg_len < screenWidth)
		{
			if (FileEOF(fnbr))
			{
				eol = true;
				break;
			}
			int c = MMfgetc(fnbr);
			if (c == '\r')
				continue;
			if (c == '\n')
			{
				eol = true;
				break;
			}
			if (c <= 0)
				continue;
			if (c == '\t')
				c = ' ';
			seg[seg_len++] = (char)c;
		}

		if (eol)
		{
			// End of line: print remaining segment (if any) and newline.
			// seg_len==0 means an empty line; produce no output to match
			// the existing printWrappedText("") behaviour.
			if (seg_len > 0)
			{
				seg[seg_len] = 0;
				MMPrintString(seg);
				ListNewLine(&listcnt, all);
			}
			break;
		}

		// Segment is full and the line continues — need to wrap.
		// Find the last space in the segment (word-wrap break point).
		int last_space = -1;
		for (int i = 0; i < seg_len; i++)
			if (seg[i] == ' ')
				last_space = i;

		if (last_space >= 0)
		{
			// Word-wrap: print up to (not including) the space.
			seg[last_space] = 0;
			MMPrintString(seg);
			ListNewLine(&listcnt, all);
			// Carry chars after the space forward into the next segment.
			int carry = seg_len - last_space - 1;
			memmove(seg, seg + last_space + 1, carry);
			seg_len = carry;
		}
		else
		{
			// No space found: hard-break at screen width.
			seg[seg_len] = 0;
			MMPrintString(seg);
			ListNewLine(&listcnt, all);
			seg_len = 0;
		}
	}

	return listcnt;
}

// Count the number of screen rows that file_display_line would produce for
// the next file line, using the same word-wrap algorithm.  Seeks back to the
// start of the line afterwards so the caller can re-read and display it.
// Returns 0 for empty lines (matching countWrappedLines("") == 0).
static int file_count_line_rows(int fnbr, int screenWidth)
{
	int saved_pos = filegetpos(fnbr);
	char seg[STRINGSIZE];
	int seg_len = 0;
	int rows = 0;

	for (;;)
	{
		bool eol = false;
		while (seg_len < screenWidth)
		{
			if (FileEOF(fnbr))
			{
				eol = true;
				break;
			}
			int c = MMfgetc(fnbr);
			if (c == '\r')
				continue;
			if (c == '\n')
			{
				eol = true;
				break;
			}
			if (c <= 0)
				continue;
			if (c == '\t')
				c = ' ';
			seg[seg_len++] = (char)c;
		}

		if (eol)
		{
			if (seg_len > 0)
				rows++;
			break;
		}

		// Segment full — wrap and continue counting.
		int last_space = -1;
		for (int i = 0; i < seg_len; i++)
			if (seg[i] == ' ')
				last_space = i;

		rows++;
		if (last_space >= 0)
		{
			int carry = seg_len - last_space - 1;
			memmove(seg, seg + last_space + 1, carry);
			seg_len = carry;
		}
		else
		{
			seg_len = 0;
		}
	}

	positionfile(fnbr, saved_pos, false);
	return rows;
}

void MIPS16 ListFile(char *pp, int all)
{
	int fnbr;
	int ListCnt = CurrentY / (FontTable[gui_font >> 4][1] * (gui_font & 0b1111)) + 2;
	fnbr = FindFreeFileNbr();
	if (!BasicFileOpen(pp, fnbr, FA_READ))
		return;
#ifndef PICOMITEMIN
	if (ConsoleRedirect)
	{
		/* LIST ALL #n, file$: the file as it is - every line, blank ones and tabs included, unwrapped - each line
		   ended CR LF, for a printer or a copy in another file (the screen's word wrap is for the screen). */
		int c, midline = 0;
#ifdef LOADER
		LptListed(ConsoleRedirect, pp); // (its name heads the pages: Lpt.c)
#endif
		while (!FileEOF(fnbr))
		{
			c = MMfgetc(fnbr);
			if (c == '\r' || c < 0)
				continue;
			if (c == '\n')
			{
				MMPrintString("\r\n");
				midline = 0;
				routinechecks();
				CheckAbort();
				continue;
			}
			MMputchar((char)c, 0);
			midline = 1;
		}
		if (midline)
			MMPrintString("\r\n"); // a last line with no line end
		FileClose(fnbr);
		return;
	}
#endif
	while (!FileEOF(fnbr))
	{
		ListCnt = file_display_line(fnbr, Option.Width, ListCnt, all);
		routinechecks();
		CheckAbort();
	}
	FileClose(fnbr);
}

#define LIST_MAX_PAGES 64

static int countWrappedLines(const char *text, int screenWidth)
{
	int len = strlen(text);
	int start = 0, count = 0;
	while (start < len)
	{
		int end = start + screenWidth;
		if (end >= len)
		{
			count++;
			break;
		}
		int lastSpace = -1;
		for (int i = start; i < end; i++)
			if (text[i] == ' ')
				lastSpace = i;
		if (lastSpace != -1)
		{
			count++;
			start = lastSpace + 1;
		}
		else
		{
			count++;
			start += screenWidth;
		}
	}
	return count;
}

void ListFilePaged(char *pp, int always_wait)
{
	if (CurrentLinePtr)
		StandardError(10); // a paged listing is the prompt's: LIST ALL in a program (Peter)
	int fnbr;
	int page_starts[LIST_MAX_PAGES];
	int nstarts, cur_page, list_cnt;
	int page_threshold = Option.Height - overlap;
	bool need_clear = false;

	fnbr = FindFreeFileNbr();
	if (!BasicFileOpen(pp, fnbr, FA_READ))
		return;

	page_starts[0] = 0;
	nstarts = 1;
	cur_page = 0;

	for (;;)
	{
		if (need_clear && Option.DISPLAY_CONSOLE)
		{
			ClearScreen(gui_bcolour);
			CurrentX = 0;
			CurrentY = 0;
		}
		need_clear = true;

		positionfile(fnbr, page_starts[cur_page], false);
		list_cnt = 2;
		bool overflowed = false;

		while (!FileEOF(fnbr))
		{
			int line_pos = filegetpos(fnbr);
			// Count rows this line will occupy without consuming it, then
			// display it.  file_count_line_rows seeks back to line_pos.
			int rows = file_count_line_rows(fnbr, Option.Width);
			if (list_cnt > 2 && list_cnt + rows >= page_threshold)
			{
				if (cur_page + 1 >= nstarts && nstarts < LIST_MAX_PAGES)
					page_starts[nstarts++] = line_pos;
				overflowed = true;
				break;
			}
			list_cnt = file_display_line(fnbr, Option.Width, list_cnt, true);
			routinechecks();
			CheckAbort();
		}

		clearrepeat();
		if (cur_page == 0 && !overflowed && !always_wait)
			break; // entire file fitted on the first page - no prompt needed
		if (cur_page > 0)
			MMPrintString(overflowed ? "UP=prev  ANY KEY=next ..." : "UP=prev  ANY KEY=quit ...");
		else
			MMPrintString("PRESS ANY KEY ...");

		int c = -1;
		while (c == -1)
		{
			routinechecks();
			c = MMInkey();
		}
		MMPrintString("\r                              \r");

		if (c == UP)
		{
			if (cur_page > 0)
				cur_page--;
			/* else UP on page 0: no-op, loop re-displays page 0 */
		}
		else if (!overflowed)
			break;
		else if (cur_page + 1 < nstarts)
			cur_page++;
		else
			break;
	}

	FileClose(fnbr);
}

void MIPS16 ListNewLine(int *ListCnt, int all)
{
	unsigned char noscroll = Option.NoScroll;
	if (ConsoleRedirect)
		all = 1; // (#n's output is not paged)
	if (!all && (void *)ReadBuffer != (void *)DisplayNotSet)
		Option.NoScroll = 0;
	MMPrintString("\r\n");
	(*ListCnt)++;
	if (!all && *ListCnt >= Option.Height - overlap)
	{
		clearrepeat();
		MMPrintString("PRESS ANY KEY ...");
		MMgetchar();
		MMPrintString("\r                 \r");
		if (Option.DISPLAY_CONSOLE)
		{
			ClearScreen(gui_bcolour);
			CurrentX = 0;
			CurrentY = 0;
		}
		*ListCnt = 2;
	}
	Option.NoScroll = noscroll;
}

void MIPS16 ListProgram(unsigned char *p, int all)
{
	if (!all && CurrentLinePtr)
		StandardError(10); // (paged: the prompt's, as LIST's; LIBRARY LIST ALL in a program)
	char b[STRINGSIZE * 2]; // (a line, and what format_string() adds to wrap it)
	char *pp;
	int ListCnt = CurrentY / (FontTable[gui_font >> 4][1] * (gui_font & 0b1111)) + 2;
	while (!(*p == 0 || *p == 0xff))
	{ // normally a LIST ends at the break so this is a safety precaution
		if (*p == T_NEWLINE)
		{
			p = llist((unsigned char *)b, p); // otherwise expand the line
			if (!(b[0] == '\'' && b[1] == '#'))
			{
				pp = b;
				if (Option.continuation && !ConsoleRedirect) // a listing sent to #n is not wrapped
				{
					format_string(pp, Option.Width);
					while (*pp)
					{
						if (*pp == '\n')
						{
							ListNewLine(&ListCnt, all);
							pp++;
							continue;
						}
						MMputchar(*pp++, 0);
					}
				}
				else
				{
					while (*pp)
					{
						if (MMCharPos > Option.Width)
							ListNewLine(&ListCnt, all);
						MMputchar(*pp++, 0);
					}
				}
#ifndef USBKEYBOARD
				// fflush(stdout);
				tud_cdc_write_flush();
#endif
				ListNewLine(&ListCnt, all);
				routinechecks();
				CheckAbort();
				if (p[0] == 0 && p[1] == 0)
					break; // end of the listing ?
			}
		}
	}
}

void ListProgramPaged(unsigned char *prog)
{
	if (CurrentLinePtr)
		StandardError(10); // a paged listing is the prompt's: LIST ALL in a program (Peter)
	char b[STRINGSIZE * 2]; // (a line, and what format_string() adds to wrap it)
	char *pp;
	unsigned char *page_starts[LIST_MAX_PAGES];
	int nstarts = 1, cur_page = 0;
	int page_threshold = Option.Height - overlap;
	bool need_clear = false;

	// Nothing to list - return immediately rather than prompting "PRESS ANY KEY"
	if (prog == NULL || *prog == 0 || *prog == 0xff)
		return;

	page_starts[0] = prog;

	for (;;)
	{
		if (need_clear && Option.DISPLAY_CONSOLE)
		{
			ClearScreen(gui_bcolour);
			CurrentX = 0;
			CurrentY = 0;
		}
		need_clear = true;

		unsigned char *p = page_starts[cur_page];
		int list_cnt = 2;
		bool overflowed = false;

		while (!(*p == 0 || *p == 0xff))
		{
			if (*p == T_NEWLINE)
			{
				unsigned char *line_start = p;
				p = llist((unsigned char *)b, p);
				if (b[0] == '\'' && b[1] == '#')
					continue;

				pp = b;
				int rows = countWrappedLines(pp, Option.Width);
				if (list_cnt > 2 && list_cnt + rows >= page_threshold)
				{
					if (cur_page + 1 >= nstarts && nstarts < LIST_MAX_PAGES)
						page_starts[nstarts++] = line_start;
					overflowed = true;
					break;
				}

				if (Option.continuation)
				{
					format_string(pp, Option.Width);
					while (*pp)
					{
						if (*pp == '\n')
						{
							ListNewLine(&list_cnt, true);
							pp++;
							continue;
						}
						MMputchar(*pp++, 0);
					}
				}
				else
				{
					while (*pp)
					{
						if (MMCharPos > Option.Width)
							ListNewLine(&list_cnt, true);
						MMputchar(*pp++, 0);
					}
				}
#ifndef USBKEYBOARD
				tud_cdc_write_flush();
#endif
				ListNewLine(&list_cnt, true);
				routinechecks();
				CheckAbort();
				if (p[0] == 0 && p[1] == 0)
					break;
			}
		}

		clearrepeat();
		if (cur_page == 0 && !overflowed)
			break; // entire program fitted on the first page - no prompt needed
		if (cur_page > 0)
			MMPrintString(overflowed ? "UP=prev  ANY KEY=next ..." : "UP=prev  ANY KEY=quit ...");
		else
			MMPrintString("PRESS ANY KEY ...");

		int c = -1;
		while (c == -1)
		{
			routinechecks();
			c = MMInkey();
		}
		MMPrintString("\r                              \r");

		if (c == UP)
		{
			if (cur_page > 0)
				cur_page--;
		}
		else if (!overflowed)
			break;
		else if (cur_page + 1 < nstarts)
			cur_page++;
		else
			break;
	}
}

#ifdef LOADER
#include "Loader.h"
#endif
bool ProgramRunStarted = false; // set where do_run starts the program; the prompt runs MM.END when it runs off its end
/* Set where CHAIN, RAM CHAIN and FLASH CHAIN start the next program, cleared by
   ClearRuntime(true), which every other way of starting one goes through.
   LIBRARY LOAD refuses to run in a chained program: its restart clears the
   runtime, and with it the variables the chain kept. */
bool ChainedProgram = false;
void MIPS16 do_run(unsigned char *cmdline, bool CMM2mode)
{
	extern void ResetPerfCounters(void);
	ResetPerfCounters();
#if defined(PICOMITEBTH) || defined(PICOMITEHDMIBTH)
	{ // a Bluetooth speaker's stream stopped, as the program's sounds are (bluetooth/BTAudio.c)
		extern void bt_audio_stream_stop(void);
		bt_audio_stream_stop();
	}
#endif
#if defined(USBKEYBOARD) && defined(GUICONTROLS) && defined(PICOMITEVGA)
	/* Erase the OSK and surrender the reserved strip up front. Calling
	   this AFTER the conditional ClearScreen / library run below would let
	   those paths trigger an OSK redraw via the ClearScreen hook, leaving
	   the keyboard visible after the program starts. */
	OSK_OnRunStart();
#endif
	// RUN [ filename$ ] [, cmd_args$ ]
	unsigned char *filename = (unsigned char *)"", *cmd_args = (unsigned char *)"";
	unsigned char *cmdbuf = GetTempStrMemory();
	memcpy(cmdbuf, cmdline, STRINGSIZE);
	getcsargs(&cmdbuf, 3);
	switch (argc)
	{
	case 0:
		break;
	case 1:
		filename = getCstring(argv[0]);
		break;
	case 2:
		cmd_args = getCstring(argv[1]);
		break;
	default:
		filename = getCstring(argv[0]);
		if (*argv[2])
			cmd_args = getCstring(argv[2]);
		break;
	}

	// The memory allocated by getCstring() is not preserved across
	// a call to FileLoadProgram() so we need to cache 'filename' and
	// 'cmd_args' on the stack.
	unsigned char buf[MAXSTRLEN + 1];
	if (snprintf((char *)buf, MAXSTRLEN + 1, "\"%s\",%s", filename, cmd_args) > MAXSTRLEN)
	{
		error("RUN command line too long");
	}
	unsigned char *pcmd_args = buf + strlen((char *)filename) + 3; // *** THW 16/4/23
#ifdef LOADER
	if (*filename && LoaderIsApp((char *)filename))
	{ // a loadable program (misc/Loader.c): run, then on with the next statement; nothing of BASIC's is cleared
		LoaderRun((char *)filename, (char *)pcmd_args);
		return;
	}
#endif

#ifdef rp2350
	if (CMM2mode)
	{
		if (*filename && !FileLoadCMM2Program((char *)buf, false))
			return;
	}
	else
	{
#endif
		if (*filename && !FileLoadProgram(buf, false, false))
			return;
#ifdef rp2350
	}
#endif
	ClearRuntime(true);
	if (PrepareProgram(true))
	{
		// Error in program - print message and don't run
		PrintPreprogramError();
		return;
	}
	if (Option.DISPLAY_CONSOLE && (SPIREAD || Option.NoScroll))
	{
		ClearScreen(gui_bcolour);
		CurrentX = 0;
		CurrentY = 0;
	}
	// Create a global constant MM.CMDLINE$ containing 'cmd_args'.
	//    void *ptr = findvar((unsigned char *)"MM.CMDLINE$", V_FIND | V_DIM_VAR | T_CONST);
	CtoM(pcmd_args);
	//    memcpy(cmdlinebuff, pcmd_args, *pcmd_args + 1); // *** THW 16/4/23
	Mstrcpy(cmdlinebuff, pcmd_args);
	IgnorePIN = false;
	//	uint8_t *dummy __attribute((unused))=GetMemory(STRINGSIZE);
	if (LibPresent())
		ExecuteProgram(LibMemory); // run anything that might be in the library
	if (*ProgMemory != T_NEWLINE)
		return; // no program to run
#ifdef PICOMITEWEB
	cleanserver();
#endif
#ifndef USBKEYBOARD
	if (mouse0 == false && Option.MOUSE_CLOCK)
		initMouse0(0); // see if there is a mouse to initialise
#endif
	ProgramRunStarted = true;
	nextstmt = ProgMemory;
}
/** @endcond */
/* LIST ALL #n, LIST PINS #n, OPTION LIST #n, LIBRARY LIST ALL #n, FLASH LIST #n: a first argument #n, as PRINT's,
   sends the command's output to the open file or COM port n (PicoMite.c ConsoleRedirect).  Returns where the
   arguments after it start, past its comma, or p unchanged when there is no #n.  The command clears ConsoleRedirect
   when it ends; error() and do_end() clear it too. */
unsigned char *OutputRedirect(unsigned char *p)
{
#ifndef PICOMITEMIN
	int t = T_INT, fnbr;
	MMFLOAT f;
	long long int i64;
	unsigned char *s;
	skipspace(p);
	if (*p != '#')
		return p;
	p = evaluate(p + 1, &f, &i64, &s, &t, false);
	fnbr = (t & T_NBR) ? FloatToInt32(f) : (int)i64;
	if (fnbr < 1 || fnbr > MAXOPENFILES)
		StandardError(18);
	if (FileTable[fnbr].com == 0)
		StandardError(19);
	skipspace(p);
	if (*p == ',')
	{
		p++;
		skipspace(p); // FILES works on the text that follows
	}
	else if (!(*p == 0 || *p == '\''))
		SyntaxError();
	ConsoleRedirect = fnbr;
	ConsoleRedirectDepth = ExecDepth;
#endif
	return p;
}
/* MM.INFO(PINNO "GPn") for LIST PINS: the physical pin of GPn, the radio's and HDMI's reserved ones included */
static int ListPinNo(int gp)
{
#if defined(CYW43_ON_BOARD)
	if (gp == 23)
		return 41;
	if (gp == 24)
		return 42;
	if (gp == 25)
		return 43;
	if (gp == 29)
		return 44;
#endif
#ifdef HDMI
	if (gp >= 12 && gp <= 19)
	{
		static const unsigned char hdmipin[8] = {16, 17, 19, 20, 21, 22, 24, 25};
		return hdmipin[gp - 12];
	}
#endif
	return codemap(gp);
}
/* LIST PINS [ALL] [#n]: each GP pin, its physical pin and its use, as MM.INFO(PIN) gives it.  This was a tokenised BASIC
   program (If MM.DISPLAY Then CLS; If MM.WIDTH <= 40 Then FONT 7; a PRINT for each pin, with a "Press any key to
   continue" every MM.HEIGHT - 3 lines) and prints the same, in columns of its own; sent to #n it leaves the screen alone and is not paged,
   and with ALL it is not paged either. */
static void ListPins(int all)
{
	char s[STRINGSIZE];
	int maxgp, lines;
#ifdef rp2350
	maxgp = (rp2350a ? 29 : 47); // MM.INFO(MAX GP)
#else
	maxgp = 29;
#endif
	if (!ConsoleRedirect)
	{
		if (Option.DISPLAY_CONSOLE)
		{
			unsigned char *save = cmdline;
			cmdline = (unsigned char *)"";
			cmd_cls();
			cmdline = save;
		}
		if ((Option.DISPLAY_CONSOLE ? HRes / (short)(FontTable[gui_font >> 4][0] * (gui_font & 0b1111)) : Option.Width) <= 40)
			SetFont(((7 - 1) << 4) | 1);
	}
	lines = (Option.DISPLAY_CONSOLE ? VRes / (short)(FontTable[gui_font >> 4][1] * (gui_font & 0b1111)) : Option.Height) - 3;
	for (int gp = 0; gp <= maxgp; gp++)
	{
		int pin = ListPinNo(gp);
		sprintf(s, "GP%-3d%4d  ", gp, pin); // (columns that line up whatever OPTION TAB is)
		MMPrintString(s);
		PinStatusText(pin, s);
		MMPrintString(s);
		MMPrintString("\r\n");
		if (!all && !ConsoleRedirect && lines > 0 && gp % lines == 0 && gp != 0)
		{
			MMPrintString("Press any key to continue");
			while (MMInkey() == -1)
				CheckAbort();
			MMPrintString("\r\n");
		}
		CheckAbort();
	}
}
static void do_list(void);
void MIPS16 cmd_list(void)
{
	do_list();
	ConsoleRedirect = 0; // (what went to #n has gone)
}
static void MIPS16 do_list(void)
{
	THREAD_MAIN_ONLY(); // (it takes the console, and pages it: Thread.c)
	unsigned char *p;
	int i, j, k, m, step;
	if ((p = checkstring(cmdline, (unsigned char *)"ALL")))
	{
		p = OutputRedirect(p); // LIST ALL #n [, file$]
		if (!(*p == 0 || *p == '\''))
		{
			if (!ConsoleRedirect && Option.DISPLAY_CONSOLE && (SPIREAD || Option.NoScroll))
			{
				ClearScreen(gui_bcolour);
				CurrentX = 0;
				CurrentY = 0;
			}
			getcsargs(&p, 1);
			char *buff = GetTempStrMemory();
			strcpy(buff, (char *)getCstring(argv[0]));
			AppendDefaultExtension(buff, ".bas");
			ListFile(buff, true);
		}
		else
		{
			if (!ConsoleRedirect && Option.DISPLAY_CONSOLE && (SPIREAD || Option.NoScroll))
			{
				ClearScreen(gui_bcolour);
				CurrentX = 0;
				CurrentY = 0;
			}
#ifdef LOADER
			LptListed(ConsoleRedirect, NULL); // (the program's name heads the pages: Lpt.c)
#endif
			ListProgram(ProgMemory, true);
			checkend(p);
		}
	}
	else if ((p = checkstring(cmdline, (unsigned char *)"OPTIONS")))
	{
		OutputRedirect(p); // LIST OPTIONS #n: and VARIABLES, COLLISIONS, TYPE, SYSTEM I2C, COMMANDS and FUNCTIONS (28 Dec 2026)
		printoptions();
	}
	else if ((p = checkstring(cmdline, (unsigned char *)"VARIABLES")))
	{
		int count = 0;
		int64_t *dest = NULL;
		char *buff = NULL;
		int j = 0;
		int all = 0;
		unsigned char *q;
		if ((q = checkstring(p, (unsigned char *)"ALL")))
		{ // LIST VARIABLES ALL: not paged
			all = 1;
			p = q;
		}
		p = OutputRedirect(p); // LIST VARIABLES [ALL] [#n]
		getcsargs(&p, 1);
		if (argc)
		{
			j = (parseintegerarray(argv[0], &dest, 1, 1, NULL, true, NULL) - 1) * 8;
			dest[0] = 0;
		}
		if (!all && !ConsoleRedirect && dest == NULL && CurrentLinePtr)
			StandardError(10); // a paged listing is the prompt's: LIST VARIABLES ALL in a program (Peter)
		for (int i = 0; i < MAXVARS; i++)
		{
#ifdef STRUCTENABLED
			if (VREC(i)->type & (T_INT | T_STR | T_NBR | T_STRUCT))
#else
			if (VREC(i)->type & (T_INT | T_STR | T_NBR))
#endif
			{
				count++;
			}
		}
		if (!count)
			return;
		char **c = GetTempMainMemory(count * sizeof(*c) + count * (MAXVARLEN + 30));
		for (int i = 0, j = 0; i < MAXVARS; i++)
		{
			char out[MAXVARLEN + 30];
#ifdef STRUCTENABLED
			if (VREC(i)->type & (T_INT | T_STR | T_NBR | T_STRUCT))
#else
			if (VREC(i)->type & (T_INT | T_STR | T_NBR))
#endif
			{
				if (VREC(i)->level == 0)
					strcpy(out, "DIM ");
				else
					strcpy(out, "LOCAL ");
#ifdef STRUCTENABLED
				// Handle structure types
				if (VREC(i)->type & T_STRUCT)
				{
					// size field holds struct index
					int struct_idx = (int)VREC(i)->size;
					if (struct_idx >= 0 && struct_idx < g_structcnt)
					{
						strncat(out, (char *)VREC(i)->name, MAXVARLEN); // (a 32-character STATIC name has no zero)
						// Array dimensions for structs
						if (DimIsRealArray(RAW_DIM((*VREC(i)), 0)))
						{
							strcat(out, "(");
							for (int k = 0; k < MAXDIM; k++)
							{
								if (DimIsRealArray(RAW_DIM((*VREC(i)), k)))
								{
									char s[20];
									IntToStr(s, (int64_t)DimUpper(RAW_DIM((*VREC(i)), k)), 10);
									strcat(out, s);
								}
								if (k < MAXDIM - 1 && DimIsRealArray(RAW_DIM((*VREC(i)), k + 1)))
									strcat(out, ",");
							}
							strcat(out, ")");
						}
						strcat(out, " AS ");
						strcat(out, (char *)g_structtbl[struct_idx]->name);
					}
					else
					{
						strncat(out, (char *)VREC(i)->name, MAXVARLEN); // (a 32-character STATIC name has no zero)
						strcat(out, " AS <invalid>");
					}
					// Skip to c[j] assignment for struct types
					c[j] = (char *)((int)c + sizeof(char *) * count + j * (MAXVARLEN + 30));
					strcpy(c[j], out);
					j++;
					continue;
				}
#endif
				if (!(VREC(i)->namelen & NAMELEN_EXPLICIT))
				{
					if (VREC(i)->type & T_INT)
					{
						if (!(VREC(i)->namelen & NAMELEN_EXPLICIT))
							strcat(out, "INTEGER ");
					}
					if (VREC(i)->type & T_STR)
					{
						if (!(VREC(i)->namelen & NAMELEN_EXPLICIT))
							strcat(out, "STRING ");
					}
					if (VREC(i)->type & T_NBR)
					{
						if (!(VREC(i)->namelen & NAMELEN_EXPLICIT))
							strcat(out, "FLOAT ");
					}
				}
				strncat(out, (char *)VREC(i)->name, MAXVARLEN); // (a 32-character STATIC name has no zero)
				if (VREC(i)->type & T_INT)
				{
					if (VREC(i)->namelen & NAMELEN_EXPLICIT)
						strcat(out, "%");
				}
				if (VREC(i)->type & T_STR)
				{
					if (VREC(i)->namelen & NAMELEN_EXPLICIT)
						strcat(out, "$");
				}
				if (VREC(i)->type & T_NBR)
				{
					if (VREC(i)->namelen & NAMELEN_EXPLICIT)
						strcat(out, "!");
				}
				if (DimIsRealArray(RAW_DIM((*VREC(i)), 0)))
				{
					strcat(out, "(");
					for (int k = 0; k < MAXDIM; k++)
					{
						if (DimIsRealArray(RAW_DIM((*VREC(i)), k)))
						{
							char s[20];
							IntToStr(s, (int64_t)DimUpper(RAW_DIM((*VREC(i)), k)), 10);
							strcat(out, s);
						}
						if (k < MAXDIM - 1 && DimIsRealArray(RAW_DIM((*VREC(i)), k + 1)))
							strcat(out, ",");
					}
					strcat(out, ")");
				}
				c[j] = (char *)((int)c + sizeof(char *) * count + j * (MAXVARLEN + 30));
				strcpy(c[j], out);
				j++;
			}
		}
		sortStrings(c, count);
		int ListCnt = 2;
		if (dest == NULL)
		{
			for (int i = 0; i < count; i++)
			{
				MMPrintString(c[i]);
				if (Option.DISPLAY_CONSOLE)
					ListNewLine(&ListCnt, all);
				else
					MMPrintString("\r\n");
			}
		}
		else
		{
			int ol = 0;
			buff = (char *)&dest[1];
			*buff = 0; // terminate so the first strcat() starts at offset 0; dest[0]=0
					   // only zeroes the length prefix, not the data region, which is
					   // garbage in a reused array (a crash once it lives in PSRAM)
			for (int i = 0; i < count; i++)
			{
				if (ol + strlen(c[i]) + 2 > j)
					StandardError(23);
				else
					ol += strlen(c[i]) + 2;
				strcat(buff, c[i]);
				strcat(buff, "\r\n");
			}
			dest[0] = ol;
		}
	}
	else if ((p = checkstring(cmdline, (unsigned char *)"COLLISIONS")))
	{
		p = OutputRedirect(p);
		checkend(p);
		int list_cnt = 2;
		int local_slots = GetLocalVarHashSize();
		int global_slots = GetGlobalVarHashSize();
		if (local_slots < 1 || local_slots >= MAXVARS)
			local_slots = MAXLOCALVARS;
		if (global_slots < 1 || local_slots + global_slots != MAXVARS)
			global_slots = MAXVARS - local_slots;

		int groups = 0;
		perf_print("LOCAL: none\r\n", &list_cnt); // locals are a stack now, not hashed (P6 F2)
		groups += PrintCollisionDomain("GLOBAL", local_slots, MAXVARS, global_slots, 0, &list_cnt);
		if (groups == 0)
			perf_print("No hash collisions found\r\n", &list_cnt);
	}
#ifdef STRUCTENABLED
	else if ((p = checkstring(cmdline, (unsigned char *)"TYPE")))
	{
		// LIST TYPE [#n,] [typename] - Display structure type definitions
		p = OutputRedirect(p);
		int i, j;
		unsigned char typename[MAXVARLEN + 1];
		int found = -1;

		skipspace(p);

		if (*p && *p != '\'')
		{
			// Specific type name provided
			int namelen = 0;
			while (isnamechar(*p) && namelen < MAXVARLEN)
			{
				typename[namelen++] = mytoupper(*p++);
			}
			typename[namelen] = 0;

			// Find the type
			for (i = 0; i < g_structcnt; i++)
			{
				if (strcmp((char *)typename, (char *)g_structtbl[i]->name) == 0)
				{
					found = i;
					break;
				}
			}
			if (found < 0)
				error("TYPE not found");
		}

		if (g_structcnt == 0)
		{
			MMPrintString("No structure types defined\r\n");
			return;
		}

		// Print structure(s)
		for (i = 0; i < g_structcnt; i++)
		{
			if (found >= 0 && i != found)
				continue;

			struct s_structdef *sd = g_structtbl[i];
			char buf[128];

			MMPrintString("TYPE ");
			MMPrintString((char *)sd->name);
			MMPrintString("\r\n");

			for (j = 0; j < sd->num_members; j++)
			{
				struct s_structmember *sm = &sd->members[j];
				char typestr[48];
				char dimstr[64] = "";

				// Build dimension string if array
				if (DimIsAllocated(RAW_DIM(*sm, 0)))
				{
					strcpy(dimstr, "(");
					for (int d = 0; d < MAXDIM && !DimIsEnd(RAW_DIM(*sm, d)); d++)
					{
						if (d > 0)
							strcat(dimstr, ",");
						char numbuf[16];
						sprintf(numbuf, "%d", DimUpper(RAW_DIM(*sm, d)));
						strcat(dimstr, numbuf);
					}
					strcat(dimstr, ")");
				}

				if (sm->type & T_INT)
					strcpy(typestr, "INTEGER");
				else if (sm->type & T_NBR)
					strcpy(typestr, "FLOAT");
				else if (sm->type & T_STR)
				{
					sprintf(typestr, "STRING LENGTH %d", sm->size);
				}
				else if (sm->type & T_STRUCT)
				{
					// Show nested structure type name
					if (sm->size >= 0 && sm->size < g_structcnt)
						strcpy(typestr, (char *)g_structtbl[sm->size]->name);
					else
						strcpy(typestr, "(INVALID STRUCT)");
				}
				else
					strcpy(typestr, "?");

				MMPrintString("    ");
				MMPrintString((char *)sm->name);
				MMPrintString(dimstr);
				MMPrintString(" AS ");
				MMPrintString(typestr);
				sprintf(buf, "  ' offset=%d\r\n", sm->offset);
				MMPrintString(buf);
			}

			sprintf(buf, "END TYPE  ' size=%d bytes\r\n\r\n", sd->total_size);
			MMPrintString(buf);
		}
	}
#endif
	else if ((p = checkstring(cmdline, (unsigned char *)"PINS")))
	{
		int all = 0;
		unsigned char *q;
		if ((q = checkstring(p, (unsigned char *)"ALL")))
		{ // LIST PINS ALL: not paged
			all = 1;
			p = q;
		}
		p = OutputRedirect(p); // LIST PINS [ALL] [#n]
		checkend(p);
		if (!all && !ConsoleRedirect && CurrentLinePtr)
			StandardError(10); // a paged listing is the prompt's: LIST PINS ALL in a program (Peter)
		ListPins(all);
		return;
	}
	else if ((p = checkstring(cmdline, (unsigned char *)"SYSTEM I2C")))
	{
		p = OutputRedirect(p);
		checkend(p);
		ListSystemI2C(); // io/I2C.c
		return;
	}
	else if ((p = checkstring(cmdline, (unsigned char *)"COMMANDS")))
	{
		unsigned char *q = checkstring(p, (unsigned char *)"ALL");
		int all = q != NULL; // LIST COMMANDS ALL: not paged
		OutputRedirect(all ? q : p);
		if (!all && !ConsoleRedirect && CurrentLinePtr)
			StandardError(10); // a paged listing is the prompt's: LIST COMMANDS ALL in a program (Peter)
		int ListCnt = 2;
		step = ConsoleRedirect ? 4 : Option.DISPLAY_CONSOLE ? HRes / gui_font_width / 20 : 5; // (#n: four columns, 80 characters)
		if (!ConsoleRedirect && Option.DISPLAY_CONSOLE && (SPIREAD || Option.NoScroll))
		{
			ClearScreen(gui_bcolour);
			CurrentX = 0;
			CurrentY = 0;
		}
		m = 0;
		int x = 0;
		char **c = GetTempMainMemory((CommandTableSize + x) * sizeof(*c) + (CommandTableSize + x) * 18);
		for (i = 0; i < CommandTableSize + x; i++)
		{
			c[m] = (char *)((int)c + sizeof(char *) * (CommandTableSize + x) + m * 18);
			if (m < CommandTableSize)
				strcpy(c[m], (char *)commandtbl[i].name);
			if (*c[m] == '_' && c[m][1] != '(')
				*c[m] = '.';
			m++;
		}
		sortStrings(c, m);
		for (i = 1; i < m; i += step)
		{
			for (k = 0; k < step; k++)
			{
				if (i + k < m)
				{
					MMPrintString(c[i + k]);
					if (k != (step - 1))
						for (j = strlen(c[i + k]); j < (ConsoleRedirect ? 20 : 15); j++)
							MMputchar(' ', 1);
				}
			}
			if (Option.DISPLAY_CONSOLE)
				ListNewLine(&ListCnt, all);
			else
				MMPrintString("\r\n");
		}
		MMPrintString("Total of ");
		PInt(m - 1);
		MMPrintString(" commands\r\n");
	}
	else if ((p = checkstring(cmdline, (unsigned char *)"FUNCTIONS")))
	{
		unsigned char *q = checkstring(p, (unsigned char *)"ALL");
		int all = q != NULL; // LIST FUNCTIONS ALL: not paged
		OutputRedirect(all ? q : p);
		if (!all && !ConsoleRedirect && CurrentLinePtr)
			StandardError(10); // a paged listing is the prompt's: LIST FUNCTIONS ALL in a program (Peter)
		m = 0;
		int ListCnt = 2;
		step = ConsoleRedirect ? 4 : Option.DISPLAY_CONSOLE ? HRes / gui_font_width / 20 : 5; // (#n: four columns, 80 characters)
		if (!ConsoleRedirect && Option.DISPLAY_CONSOLE && (SPIREAD || Option.NoScroll))
		{
			ClearScreen(gui_bcolour);
			CurrentX = 0;
			CurrentY = 0;
		}
		static const char *dummy_funcs[] = {
			"Bin$(", "Oct$(", "Hex$(", "LCase$(", "UCase$(",
			"Min(", "Max(", "Left$(", "Right$(", "Eof(", "Loc(", "Lof(",
#ifdef RAYCASTER
			"Ray(", // (sprite('s token: tokenise() writes SPRITE(RAY,)
#endif
		};
		const int dummy_count = sizeof(dummy_funcs) / sizeof(dummy_funcs[0]);
		int x = 3 + MMEND + dummy_count;
		char **c = GetTempMainMemory((TokenTableSize + x) * sizeof(*c) + (TokenTableSize + x) * 20);
		for (i = 0; i < TokenTableSize + x; i++)
		{
			c[m] = (char *)((int)c + sizeof(char *) * (TokenTableSize + x) + m * 20);
			if (i < TokenTableSize)
			{
				// skip the consolidated stubs — the user-facing names are added as dummies below
				if (as_strcmpi((char *)tokentbl[i].name, "SChange$(") == 0 ||
					as_strcmpi((char *)tokentbl[i].name, "TopBottom(") == 0 ||
					as_strcmpi((char *)tokentbl[i].name, "EofLocLof(") == 0)
					continue;
				strcpy(c[m], (char *)tokentbl[i].name);
			}
			else if (i < TokenTableSize + MMEND)
				strcpy(c[m], overlaid_functions[i - TokenTableSize]);
			else if (i == TokenTableSize + MMEND)
				strcpy(c[m], "=<");
			else if (i == TokenTableSize + MMEND + 1)
				strcpy(c[m], "=>");
			else if (i == TokenTableSize + MMEND + 2)
				strcpy(c[m], "MM.Info$(");
			else
				strcpy(c[m], dummy_funcs[i - (TokenTableSize + MMEND + 3)]);
			m++;
		}
		sortStrings(c, m);
		for (i = 1; i < m - 1; i += step)
		{
			for (k = 0; k < step; k++)
			{
				if (i + k < m - 1)
				{
					MMPrintString(c[i + k]);
					if (k != (step - 1))
						for (j = strlen(c[i + k]); j < (ConsoleRedirect ? 20 : 15); j++)
							MMputchar(' ', 1);
				}
			}
			if (Option.DISPLAY_CONSOLE)
				ListNewLine(&ListCnt, all);
			else
				MMPrintString("\r\n");
		}
		MMPrintString("Total of ");
		PInt(m - 2); // (the names listed: not the table's empty last entry, sorted first, nor the hidden ~(, sorted last)
		MMPrintString(" functions and operators\r\n");
	}
	else
	{
		if (!(*cmdline == 0 || *cmdline == '\''))
		{
			getcsargs(&cmdline, 1);
			if (Option.DISPLAY_CONSOLE && (SPIREAD || Option.NoScroll))
			{
				ClearScreen(gui_bcolour);
				CurrentX = 0;
				CurrentY = 0;
			}
			char *buff = GetTempStrMemory();
			strcpy(buff, (char *)getCstring(argv[0]));
			if (!HasExtension(buff))
			{
				if (!ExistsFile(buff))
					strcat(buff, ".bas");
			}
			ListFilePaged(buff, 0);
		}
		else
		{
			ListProgramPaged(ProgMemory);
			checkend(cmdline);
		}
	}
}
#include <stdio.h>
#include <string.h>

int printWrappedText(const char *text, int screenWidth, int listcnt, int all)
{
	int length = strlen(text);
	int start = 0; // Start index of the current line
	char buff[STRINGSIZE];
	while (start < length)
	{
		int end = start + screenWidth; // Calculate the end index for the current line
		if (end >= length)
		{
			// If end is beyond the text length, just print the remaining text
			memset(buff, 0, STRINGSIZE);
			sprintf(buff, "%s", text + start);
			MMPrintString(buff);
			ListNewLine(&listcnt, all);
			break;
		}

		// Find the last space within the current screen width
		int lastSpace = -1;
		for (int i = start; i < end; i++)
		{
			if (text[i] == ' ')
			{
				lastSpace = i;
			}
		}

		if (lastSpace != -1)
		{
			// If a space is found, break at the space
			memset(buff, 0, STRINGSIZE);
			sprintf(buff, "%.*s", lastSpace - start, text + start);
			MMPrintString(buff);
			ListNewLine(&listcnt, all);
			start = lastSpace + 1; // Skip the space
		}
		else
		{
			// If no space is found, truncate at screen width
			memset(buff, 0, STRINGSIZE);
			sprintf(buff, "%.*s", screenWidth, text + start);
			MMPrintString(buff);
			ListNewLine(&listcnt, all);
			start += screenWidth;
		}
	}
	return listcnt;
}

/* HELP's file: A:/help.txt or, only when A: has none, /PicoMite/help.txt on the SD card. NULL when neither is there.
   Many boards have no SD card, so nothing about it is an error here: it is not asked for unless one is set up (InitSDCard
   stops with an error otherwise), and with OptionFileErrorAbort off a missing card, directory or file is only a "no".
   MM.ERRNO is put back, for the error that HELP then gives to be the one it gives on a board without a card. */
static char *HelpFileName(void)
{
	char *name = "A:/help.txt";
	if (ExistsFile(name) == 1)
		return name;
	if (!SDCardConfigured())
		return NULL;
	int oldfs = FatFSFileSystem, oldabort = OptionFileErrorAbort, olderrno = MMerrno;
	OptionFileErrorAbort = 0;
	name = "B:/PicoMite/help.txt";
	if (ExistsFile(name) != 1)
		name = NULL;
	OptionFileErrorAbort = oldabort;
	FatFSFileSystem = oldfs;
	MMerrno = olderrno;
	return name;
}

// a line of help.txt in buff without its line end, and without what does not fit; 0 at the end of the file
static int HelpLine(int fnbr, char *buff)
{
	char *in = buff;
	if (FileEOF(fnbr))
		return 0;
	memset(buff, 0, STRINGSIZE);
	while (!FileEOF(fnbr))
	{
		char c = FileGetChar(fnbr);
		if (c == '\n')
			break;
		if (c == '\r')
			continue;
		if (in < buff + STRINGSIZE - 1)
			*in++ = c;
	}
	return 1;
}

void cmd_help(void)
{
	getcsargs(&cmdline, 1);
	char *name = HelpFileName();
	if (name == NULL)
		error("A:/help.txt not found");
	if (!argc)
	{
		MMPrintString("Enter help and the name of the command or function\r\nUse * for multicharacter wildcard or ? for single character wildcard\r\n");
		return;
	}
	char *buff = GetTempStrMemory();
	char *p = (char *)getCstring(argv[0]);
	int fnbr = FindFreeFileNbr();
	skipspace(p);
	if (!BasicFileOpen(name, fnbr, FA_READ))
		return;
	int ListCnt = CurrentY / (FontTable[gui_font >> 4][1] * (gui_font & 0b1111)) + 2;
	bool have = false; // buff has a topic's line, read as the end of the text before it
	while (have || HelpLine(fnbr, buff))
	{
		have = false;
		if (buff[0] != '~' || !pattern_matching(p, &buff[1], 0, 0))
			continue;
		while (HelpLine(fnbr, buff)) // the topic's text, up to the next topic's line
		{
			if (buff[0] == '~')
			{
				have = true;
				ListNewLine(&ListCnt, false);
				break;
			}
			ListCnt = printWrappedText(buff, Option.Width - 1, ListCnt, false);
		}
	}
	FileClose(fnbr);
}
void MIPS16 cmd_run(void)
{
	THREAD_MAIN_ONLY(); // (the main program's only: Thread.c)
	do_run(cmdline, false);
}

void MIPS16 cmd_RunCMM2(void)
{
	do_run(cmdline, true);
}

/* Is a loop that began at this level the running SUB's, for EXIT and CONTINUE: its own, or the one that a GOSUB in it was
   made in (a GOSUB is a level too). A caller's is not: EXIT FOR in a SUB ended the loop that called it, and the program
   went on after that loop with the SUB still running. */
static bool LoopOurs(int level)
{
	for (int k = gosubindex, n = g_LocalIndex; n > level; n--)
		if (--k < 0 || substack[k] != NULL)
			return false;
	return true;
}
// the loop that EXIT FOR and CONTINUE FOR are in: the top of the stack, without a FOR whose values failed (ForPush)
static struct s_forstack *ForTop(void)
{
	while (g_forindex > 0 && g_forstack[g_forindex - 1].forptr == ForHalf && LoopOurs(g_forstack[g_forindex - 1].level))
		g_forindex--;
	if (g_forindex == 0 || !LoopOurs(g_forstack[g_forindex - 1].level))
		error("No FOR loop is in effect");
	return &g_forstack[g_forindex - 1];
}
static void NeedDo(void)
{
	if (g_doindex == 0 || !LoopOurs(g_dostack[g_doindex - 1].level))
		error("No DO loop is in effect");
}
void MIPS16 cmd_continue(void)
{
	if (*cmdline == tokenFOR)
	{
		nextstmt = ForTop()->nextptr;
		return;
	}
	if (checkstring(cmdline, (unsigned char *)"DO"))
	{
		NeedDo();
		nextstmt = g_dostack[g_doindex - 1].loopptr;
		return;
	}
	// must be a normal CONTINUE
	checkend(cmdline);
	if (CurrentLinePtr)
		StandardError(10);
	if (ContinuePoint == NULL)
		error("Cannot continue");
	//    IgnorePIN = false;
	LiveCalls = LiveLocals = 0;		   // (its calls run on: LiveFromHere)
	g_LocalIndex = ContinueLocalIndex; // a break in a SUB: its locals, and its END SUB clears its level, not level 0 (every variable)
	nextstmt = ContinuePoint;
	if (ProgMemory != ContinueProgram)
	{ // a slot's program (FLASH RUN): the prompt has made the program memory's ready for the line typed
		ProgMemory = ContinueProgram;
		PrepareProgram(false);
	}
	CurrentLinePtr = ContinueLine; // (PrepareProgram leaves NULL)
}

void MIPS16 cmd_new(void)
{
	THREAD_MAIN_ONLY(); // (the main program's only: Thread.c)
	closeframebuffer('A');
	checkend(cmdline);
	ClearProgram(true);
	FlashLoad = 0;
	uSec(250000);
	FlashWriteInit(PROGRAM_FLASH);
	safe_flash_range_erase(realflashpointer, MAX_PROG_SIZE);
	FlashWriteByte(0);
	FlashWriteByte(0);
	FlashWriteByte(0); // terminate the program in flash
	FlashWriteClose();
#ifdef PICOMITEVGA
	int mode = DISPLAY_TYPE - SCREENMODE1 + 1;
	setmode(mode, true);
#endif
	memset(inpbuf, 0, STRINGSIZE);
	longjmp(mark, 1); // jump back to the input prompt
}

void MIPS16 cmd_clear(void)
{
	THREADS_NONE(); // (every thread's variables: Thread.c)
	checkend(cmdline);
	if (g_LocalIndex)
		error("Invalid in a subroutine");
	if (CurrentLinePtr == NULL)
	{ // (at the prompt: a program that has ended leaves these on, for CONTINUE)
		UserInterruptsOff();
		for (int i = 0; i <= MAXPID; i++)
			PIDchannels[i].interrupt = NULL;
#ifdef GUICONTROLS
		GuiListsForget();
#endif
	}
	NoneKept();
	ClearVarsOnly(true);
}

void cmd_goto(void)
{
	if (isnamestartsym(*cmdline))
		nextstmt = findlabel(cmdline); // must be a label
	else
		nextstmt = findline(getinteger(cmdline), true); // try for a line number
	CurrentLinePtr = nextstmt;
}

/* ============================================================================
 * IF / ELSEIF / ELSE / ENDIF jump table
 *
 * Built by PrepareProgram so that cmd_if's false branch and cmd_else can
 * locate the matching arm or ENDIF via O(log N) binary search instead of
 * the linear GetNextCommand walk.
 *
 * Single-line IFs (IF expr THEN cmd [ELSE cmd]) are NOT entered into the
 * table — cmd_if resolves them inline from argv[].  Only IFs whose THEN is
 * the last token on the line generate entries.
 *
 * If the program is malformed (ELSE without IF, unmatched ENDIF, or an
 * unclosed IF at end of program), the affected entries are simply left
 * with next_arm == NULL / endif_tok == NULL and the run-time scan path is
 * used as a fallback — preserving the original error-reporting behaviour.
 * ============================================================================ */

#define IFTAB_MAX_NEST 64
#define IFTAB_INITIAL_CAPACITY 32

static struct iftab_entry *iftab = NULL;
static int iftab_count = 0;
static int iftab_capacity = 0;
/* iftab_lib_count is the number of entries built from LibMemory.  All
 * LibMemory entries occupy iftab[0..iftab_lib_count-1] (sorted ascending),
 * all ProgMemory entries occupy iftab[iftab_lib_count..iftab_count-1]
 * (sorted ascending).  IfTableLookup picks the slice based on whether the
 * key falls inside LibMemory's range. */
static int iftab_lib_count = 0;

void IfTableFree(void)
{
	if (iftab)
		FreeMemorySafe((void **)&iftab);
	iftab_count = 0;
	iftab_capacity = 0;
	iftab_lib_count = 0;
}

/* Forget the table WITHOUT freeing it.
 *
 * InitHeap() wipes the BASIC heap and the page bitmap together, so every
 * pointer into that heap is left dangling and the pages behind them are
 * already marked free.  iftab is one of those pointers, and iftab_capacity
 * survives the wipe, so the next IfTableFree() handed back pages that by
 * then belonged to something else.  What they belonged to was the structure
 * table - PrepareProgram allocates each TYPE definition from this heap - and
 * the IF table was then rebuilt over part of it.  GetMemory() zeroes what it
 * returns, so the definition's name survived in an earlier page while
 * total_size, its last field, read back as 0, and DIM of that type asked for
 * nought bytes.  It needed a multi-line IF in the program to show, because
 * without one IfTableBuild() allocates nothing.
 *
 * Reset the bookkeeping and drop the pointer; the memory is already gone.
 * Same treatment as the trace cache and the BBC sound state get. */
void IfTableForget(void)
{
	iftab = NULL;
	iftab_count = 0;
	iftab_capacity = 0;
	iftab_lib_count = 0;
}

static int iftab_grow(void)
{
	int newcap = iftab_capacity ? iftab_capacity * 2 : IFTAB_INITIAL_CAPACITY;
	struct iftab_entry *n = (struct iftab_entry *)GetMemoryNull(newcap * sizeof(struct iftab_entry));
	if (!n)
		return 0;
	if (iftab)
	{
		memcpy(n, iftab, iftab_count * sizeof(struct iftab_entry));
		FreeMemorySafe((void **)&iftab);
	}
	iftab = n;
	iftab_capacity = newcap;
	return 1;
}

/* Append an entry, returning its index (or -1 on allocation failure). */
static int iftab_append(unsigned char *tok, unsigned char *line_ptr)
{
	if (iftab_count >= iftab_capacity && !iftab_grow())
		return -1;
	iftab[iftab_count].tok = tok;
	iftab[iftab_count].next_arm = NULL;
	iftab[iftab_count].endif_tok = NULL;
	iftab[iftab_count].line_ptr = line_ptr;
	return iftab_count++;
}

/* Determine whether the IF at p is multi-line, ie. the THEN is the last
 * non-comment token on the line.  Same predicate used by cmd_else.  */
static int iftab_is_multiline_if(unsigned char *p)
{
	unsigned char *tp = p + sizeof(CommandToken);
	while (*tp && *tp != tokenTHEN)
		tp++;
	if (*tp)
		tp++;
	skipspace(tp);
	return (*tp == 0 || *tp == '\'');
}

/* Build IF table entries for one region (ProgMemory or LibMemory).
 * Uses a parallel "previous arm" chain (prev_arm[]) keyed by iftab index,
 * so that we can patch endif_tok for every arm of a frame when ENDIF is
 * seen, without walking through nested closed frames.  Returns 0 if the
 * heap ran out (IfTableBuild then drops the table), else 1. */
static int iftab_build_region(unsigned char *prog)
{
	if (!prog || *prog == 0xff || *prog == 0)
		return 1;

	/* Per-frame state (small fixed nesting cap; deeper nesting falls
	 * back to the linear scan at runtime). */
	int last_arm[IFTAB_MAX_NEST]; /* iftab index of most recent arm in frame */
	int sp = 0;
	int sp_extra = 0; /* over-cap nesting: just track depth so ENDIFs balance */

	/* prev_arm[i] is the previous arm index for entry i (-1 for IF, or for
	 * an ELSEIF/ELSE that we couldn't link because the frame stack was
	 * full).  Lives only during this build. */
	int prev_arm_capacity = iftab_capacity;
	int *prev_arm = NULL;
	if (prev_arm_capacity > 0)
	{
		prev_arm = (int *)GetMemoryNull(prev_arm_capacity * sizeof(int));
		if (!prev_arm)
			return 0;
	}

	unsigned char *p = prog;
	unsigned char *line_ptr = NULL;

	while (*p != 0xff)
	{
		p = GetNextCommand(p, &line_ptr, NULL);
		if (*p == 0)
			break;
		CommandToken tkn = commandtbl_at(p);

		if (tkn == cmdIF)
		{
			if (!iftab_is_multiline_if(p))
			{
				/* skip past this single-line IF */
				continue;
			}
			if (sp >= IFTAB_MAX_NEST)
			{
				sp_extra++;
			}
			else
			{
				int prev_count = iftab_count;
				int idx = iftab_append(p, line_ptr);
				if (idx < 0)
				{
					/* allocation failed: abandon */
					if (prev_arm)
						FreeMemorySafe((void **)&prev_arm);
					return 0;
				}
				/* keep prev_arm[] sized in step with iftab_capacity */
				if (iftab_capacity != prev_arm_capacity)
				{
					int *np = (int *)GetMemoryNull(iftab_capacity * sizeof(int));
					if (!np)
					{
						if (prev_arm)
							FreeMemorySafe((void **)&prev_arm);
						return 0;
					}
					if (prev_arm)
					{
						memcpy(np, prev_arm, prev_count * sizeof(int));
						FreeMemorySafe((void **)&prev_arm);
					}
					prev_arm = np;
					prev_arm_capacity = iftab_capacity;
				}
				prev_arm[idx] = -1;
				last_arm[sp++] = idx;
			}
		}
		else if (tkn == cmdELSEIF || tkn == cmdELSE_IF || tkn == cmdELSE)
		{
			if (sp_extra > 0 || sp == 0)
				continue; /* malformed or over-cap; runtime scan handles it */
			int prev = last_arm[sp - 1];
			int prev_count = iftab_count;
			int idx = iftab_append(p, line_ptr);
			if (idx < 0)
			{
				if (prev_arm)
					FreeMemorySafe((void **)&prev_arm);
				return 0;
			}
			if (iftab_capacity != prev_arm_capacity)
			{
				int *np = (int *)GetMemoryNull(iftab_capacity * sizeof(int));
				if (!np)
				{
					if (prev_arm)
						FreeMemorySafe((void **)&prev_arm);
					return 0;
				}
				if (prev_arm)
				{
					memcpy(np, prev_arm, prev_count * sizeof(int));
					FreeMemorySafe((void **)&prev_arm);
				}
				prev_arm = np;
				prev_arm_capacity = iftab_capacity;
			}
			iftab[prev].next_arm = p;
			iftab[prev].line_ptr = line_ptr; /* the line holding next_arm, so an error in this ELSEIF's condition names it */
			prev_arm[idx] = prev;
			last_arm[sp - 1] = idx;
		}
		else if (tkn == cmdENDIF || tkn == cmdEND_IF)
		{
			if (sp_extra > 0)
			{
				sp_extra--;
			}
			else if (sp > 0)
			{
				int last = last_arm[--sp];
				iftab[last].next_arm = p;
				iftab[last].line_ptr = line_ptr;
				int i = last;
				while (i >= 0)
				{
					iftab[i].endif_tok = p;
					i = prev_arm[i];
				}
			}
		}
	}

	/* Any unclosed IFs leave their entries with next_arm/endif_tok NULL.
	 * IfTableLookup callers fall back to the linear scan, which then
	 * triggers the existing "No matching ENDIF" error.               */
	if (prev_arm)
		FreeMemorySafe((void **)&prev_arm);
	return 1;
}

/* Insertion sort iftab[lo..hi-1] by tok ascending.  Each region is
 * already sorted by construction; this only fixes the LibMemory/ProgMemory
 * boundary in pathological cases.  */
static void iftab_sort_range(int lo, int hi)
{
	for (int i = lo + 1; i < hi; i++)
	{
		struct iftab_entry tmp = iftab[i];
		int j = i;
		while (j > lo && iftab[j - 1].tok > tmp.tok)
		{
			iftab[j] = iftab[j - 1];
			j--;
		}
		iftab[j] = tmp;
	}
}

/* With too little heap for the table there is no table: every IF finds its
 * ELSE or ENDIF by the scan, as before the table existed.  The prompt rebuilds
 * the table each time it comes back, and a program that stopped with "Not
 * enough memory" leaves the heap full, so an allocation that raised the error
 * itself (GetMemory) sent the prompt round that loop for ever. */
void MIPS16 IfTableBuild(void)
{
	IfTableFree();

	if (LibPresent() && LibMemory)
	{
		if (!iftab_build_region(LibMemory))
		{
			IfTableFree();
			return;
		}
		iftab_lib_count = iftab_count;
		iftab_sort_range(0, iftab_lib_count);
	}

	int prog_lo = iftab_count;
	if (!iftab_build_region(ProgMemory))
	{
		IfTableFree();
		return;
	}
	iftab_sort_range(prog_lo, iftab_count);
}

#if LOWRAM
struct iftab_entry *IfTableLookup(unsigned char *tok)
#else
struct iftab_entry *__not_in_flash_func(IfTableLookup)(unsigned char *tok)
#endif
{
	if (iftab_count == 0 || tok == NULL)
		return NULL;

	int lo, hi;
	/* Pick the slice corresponding to the region the key lives in. */
	if (iftab_lib_count > 0 &&
		tok >= LibMemory && tok < LibMemory + MAX_PROG_SIZE)
	{
		lo = 0;
		hi = iftab_lib_count;
	}
	else
	{
		lo = iftab_lib_count;
		hi = iftab_count;
	}

	while (lo < hi)
	{
		int mid = (lo + hi) >> 1;
		unsigned char *m = iftab[mid].tok;
		if (m == tok)
			return &iftab[mid];
		if (m < tok)
			lo = mid + 1;
		else
			hi = mid;
	}
	return NULL;
}

/* ============================================================================
 * Phase A3: line skip-byte verifier
 * ============================================================================
 * Walks a tokenised program region and validates that every T_NEWLINE skip
 * byte either equals T_NEWLINE_SKIP_NONE or accurately points at the next
 * T_NEWLINE / end-of-program.  Returns the number of mismatches found.
 * Used as a debug check; does not abort the program. */
/*
int g_verify_line_skip = 0; // 0 = silent off; 1 = run the check; 2 = also report counts

int MIPS16 VerifyLineSkipBytes(unsigned char *start)
{
	if (start == NULL)
		return 0;
	unsigned char *p = start;
	int mismatches = 0;
	int lines = 0;

	while (1)
	{
		// End of program: two consecutive zeros (or erased flash).
		if ((p[0] == 0 && p[1] == 0) || p[0] == 0xff)
			break;

		if (*p == T_NEWLINE)
		{
			lines++;
			unsigned char skip = p[1];

			// Find the actual next T_NEWLINE / end by structural scan.
			// We must step over T_LINENBR (3 bytes) and T_LABEL
			// (length byte + N name bytes) so that stray 0x01 bytes
			// inside line numbers or labels aren't misread as T_NEWLINE.
			unsigned char *q = p + T_NEWLINE_HDR;
			while (1)
			{
				if ((q[0] == 0 && q[1] == 0) || q[0] == 0xff)
					break;
				if (*q == T_NEWLINE)
					break;
				if (*q == T_LINENBR)
				{
					q += 3;
					continue;
				}
				if (*q == T_LABEL)
				{
					q += q[1] + 2;
					continue;
				}
				q++;
			}
			ptrdiff_t actual = q - p;
			// At end of program the per-line writer emits the line's
			// trailing 0 and the outer code writes a second 0 as the
			// program terminator, so the verifier sees 0,0 at offset
			// (skip-1) for the final line.  Accept skip == actual+1
			// in that case (the +1 byte is the program terminator that
			// would have been the next line's T_NEWLINE).
			int at_eop = (q[0] == 0 && q[1] == 0);

			if (skip != T_NEWLINE_SKIP_NONE)
			{
				if ((ptrdiff_t)skip != actual && !(at_eop && (ptrdiff_t)skip == actual + 1))
				{
					mismatches++;
					if (g_verify_line_skip)
					{
						char buf[80];
						snprintf(buf, sizeof(buf), "VerifySkip: line %d skip=%d actual=%d at %p\r\n",
								 lines, (int)skip, (int)actual, (void *)p);
						MMPrintString(buf);
					}
				}
			}

			p = q;
			continue;
		}

		p++;
	}

	if (g_verify_line_skip >= 2)
	{
		char buf[64];
		snprintf(buf, sizeof(buf), "VerifySkip: %d lines, %d mismatches\r\n", lines, mismatches);
		MMPrintString(buf);
	}
	return mismatches;
}
*/
/* The command token in front of p, which is the statement's cmdline.  tokenise
 * drops one space after a command and keeps any others, which skipspace then
 * stepped over, so p - sizeof(CommandToken) is the token only when there were
 * none (`ELSE   ' comment` missed the IF table, and cmd_else scanned for its
 * ENDIF).  The token's bytes are never spaces. */
static inline unsigned char *CmdTokenBefore(unsigned char *p)
{
	while (p[-1] == ' ')
		p--;
	return p - sizeof(CommandToken);
}

// The THEN statement of a single-line IF with an ELSE is run by cmd_if itself, and PAUSE, THREAD WAIT and the others that
// an interrupt cuts short run again after the routine: from this IF, which is kept here (each thread has its own:
// Thread.c), and its condition, known to be true, is not worked out again
unsigned char *IfResume = NULL;
static __attribute__((noinline)) bool IfGoesOn(const unsigned char *token)
{
	bool again;
	if (InterruptReturn != NULL)
		return false; // (an IF in the interrupt's routine)
	again = IfResume == token;
	IfResume = NULL;
	return again;
}
static __attribute__((noinline)) void IfThenElse(unsigned char *stmt, unsigned char *token)
{
	bool routine = InterruptReturn != NULL;
	CmdTokenPtr = token; // (a FUNCTION in the condition left its own: the statement went on at that one's END FUNCTION)
	execute_one_command(stmt);
	if (!routine && InterruptReturn == token)
		IfResume = token;
}

#if LOWRAM
void MIPS16 __not_in_flash_func(cmd_if)(void) // (in RAM on LOWRAM too since the RAM review of 2026-10-02)
{
#else
#ifdef rp2350
void __not_in_flash_func(cmd_if)(void)
#else
void MIPS16 __not_in_flash_func(cmd_if)(void)
#endif
{
#endif
	int r, i, testgoto, testelseif;
	unsigned char ss[3]; // this will be used to split up the argument line
	unsigned char *p, *tp;
	unsigned char *rp = NULL;
	/* Address of the IF / ELSEIF command token in ProgMemory (or LibMemory).
	 * Used as the key into the IF jump table built by PrepareProgram so the
	 * false-branch can skip directly to the matching ELSEIF / ELSE / ENDIF
	 * without scanning.  Updated when re-entering for an ELSEIF.            */
	unsigned char *if_token_addr = CmdTokenBefore(cmdline);

	ss[0] = tokenTHEN;
	ss[1] = tokenELSE;
	ss[2] = 0;

	testgoto = false;
	testelseif = false;

retest_an_if:
{							   // start a new block
	getargs(&cmdline, 20, ss); // getargs macro must be the first executable stmt in a block

	if (testelseif && argc > 2)
		error("Unexpected text");

	// if there is no THEN token retry the test with a GOTO.  If that fails flag an error
	if (argc < 2 || *argv[1] != ss[0])
	{
		if (testgoto)
			error("IF without THEN");
		ss[0] = tokenGOTO;
		testgoto = true;
		goto retest_an_if;
	}

	// allow for IF statements embedded inside this IF
	if (argc >= 3 && commandtbl_decode(argv[2]) == cmdIF)
		argc = 3; // this is IF xx=yy THEN IF ... so we want to evaluate only the first 3
	if (argc >= 5 && commandtbl_decode(argv[4]) == cmdIF)
		argc = 5; // this is IF xx=yy THEN cmd ELSE IF ... so we want to evaluate only the first 5

	if (argc == 4 || (argc == 5 && *argv[3] != ss[1]))
		SyntaxError();
	;

	r = (IfResume != NULL && IfGoesOn(if_token_addr)) || getnumber(argv[0]) != 0; // evaluate the expression controlling the if statement

	if (r)
	{
		// the test returned TRUE
		// first check if it is a multiline IF (ie, only 2 args)
		if (argc == 2)
		{
			// if multiline do nothing, control will fall through to the next line (which is what we want to execute next)
			;
		}
		else
		{
			// This is a standard single line IF statement
			// Because the test was TRUE we are just interested in the THEN cmd stage.
			if (*argv[1] == tokenGOTO)
			{
				cmdline = argv[2];
				cmd_goto();
				return;
			}
			else if (isdigit(*argv[2]))
			{
				nextstmt = findline(getinteger(argv[2]), true);
			}
			else
			{
				if (argc == 5)
				{
					// this is a full IF THEN ELSE and the statement we want to execute is between the THEN & ELSE
					// this is handled by a special routine
					IfThenElse(argv[2], if_token_addr);
				}
				else
				{
					// easy - there is no ELSE clause so just point the next statement pointer to the byte after the THEN token
					for (p = cmdline; *p && *p != ss[0]; p++)
						;			  // search for the token
					nextstmt = p + 1; // and point to the byte after
				}
			}
		}
	}
	else
	{
		// the test returned FALSE so we are just interested in the ELSE stage (if present)
		// first check if it is a multiline IF (ie, only 2 args)
		if (argc == 2)
		{
			/* Fast path: PrepareProgram has built a table mapping every
			 * multi-line IF / ELSEIF / ELSE token to its next sibling
			 * arm and matching ENDIF.  When present, jump directly. */
			struct iftab_entry *_ife = IfTableLookup(if_token_addr);
			if (_ife && _ife->next_arm)
			{
				unsigned char *target = _ife->next_arm;
				CommandToken ttkn = commandtbl_decode(target);
				if (ttkn == cmdELSEIF || ttkn == cmdELSE_IF)
				{
					p = target + sizeof(CommandToken);
					skipspace(p);
					CurrentLinePtr = _ife->line_ptr;
					if (*p == 0)
						SyntaxError();
					cmdline = p;
					skipelement(p);
					nextstmt = p;
					testgoto = false;
					testelseif = true;
					if_token_addr = target;
					goto retest_an_if;
				}
				/* ELSE or ENDIF — step past it and continue. */
				skipelement(target);
				nextstmt = target;
			}
			else
			{
				// search for the next ELSE, or ENDIF and pass control to the following line
				// if an ELSEIF is found re execute this function to evaluate the condition following the ELSEIF
				i = 1;
				p = nextstmt;
				while (1)
				{
					p = GetNextCommand(p, &rp, (unsigned char *)"No matching ENDIF");
					CommandToken tkn = commandtbl_at(p);
					if (tkn == cmdtoken)
					{
						// found a nested IF command, we now need to determine if it is a single or multiline IF
						// search for a THEN, then check if only white space follows.  If so, it is multiline.
						tp = p + sizeof(CommandToken);
						while (*tp && *tp != ss[0])
							tp++;
						if (*tp)
							tp++; // step over the THEN
						skipspace(tp);
						if (*tp == 0 || *tp == '\'') // yes, only whitespace follows
							i++;					 // count it as a nested IF
						else						 // no, it is a single line IF
							skipelement(p);			 // skip to the end so that we avoid an ELSE
						continue;
					}

					if (tkn == cmdELSE && i == 1)
					{
						// found an ELSE at the same level as this IF.  Step over it and continue with the statement after it
						skipelement(p);
						nextstmt = p;
						break;
					}

					if ((tkn == cmdELSEIF || tkn == cmdELSE_IF) && i == 1)
					{
						// we have found an ELSEIF statement at the same level as our IF statement
						// setup the environment to make this function evaluate the test following ELSEIF and jump back
						// to the start of the function.  This is not very clean (it uses the dreaded goto for a start) but it works
						if_token_addr = p;		   /* token addr before increment */
						p += sizeof(CommandToken); // step over the token
						skipspace(p);
						CurrentLinePtr = rp;
						if (*p == 0)
							SyntaxError();
						; // there must be a test after the elseif
						cmdline = p;
						skipelement(p);
						nextstmt = p;
						testgoto = false;
						testelseif = true;
						goto retest_an_if;
					}

					if (tkn == cmdENDIF || tkn == cmdEND_IF)
						i--; // found an ENDIF so decrement our nested counter
					if (i == 0)
					{
						// found our matching ENDIF stmt.  Step over it and continue with the statement after it
						skipelement(p);
						nextstmt = p;
						break;
					}
				}
			}
		}
		else
		{
			// this must be a single line IF statement
			// check if there is an ELSE on the same line
			if (argc == 5)
			{
				// there is an ELSE command
				if (isdigit(*argv[4]))
					// and it is just a number, so get it and find the line
					nextstmt = findline(getinteger(argv[4]), true);
				else
				{
					/*						// there is a statement after the ELSE clause  so just point to it (the byte after the ELSE token)
											for(p = cmdline; *p && *p != ss[1]; p++);	// search for the token
											nextstmt = p + 1;							// and point to the byte after
					*/
					// IF <condition> THEN <statement1> ELSE <statement2>
					// Find and read the THEN function token.
					for (p = cmdline; *p && *p != ss[0]; p++)
					{
					}
					// Skip the command that <statement1> must start with.
					p++;
					skipspace(p);
					p += sizeof(CommandToken);
					// Find and read the ELSE function token.
					for (; *p && *p != ss[1]; p++)
						;
					nextstmt = p + 1; // The statement after the ELSE token.
				}
			}
			else
			{
				// no ELSE on a single line IF statement, so just continue with the next statement
				skipline(cmdline);
				nextstmt = cmdline;
			}
		}
	}
}
}

#if LOWRAM
void cmd_else(void)
{
#else
void __not_in_flash_func(cmd_else)(void)
{
#endif
	int i;
	unsigned char *p, *tp;

	if (cmdtoken == cmdELSE)
		checkend(cmdline);

	/* Fast path: PrepareProgram has built a table mapping every ELSE /
	 * ELSEIF / ELSE_IF token to its matching ENDIF.  cmdline points past
	 * the command token and any spaces after it (CmdTokenBefore).        */
	{
		unsigned char *_else_token = CmdTokenBefore(cmdline);
		struct iftab_entry *_ife = IfTableLookup(_else_token);
		if (_ife && _ife->endif_tok)
		{
			p = _ife->endif_tok;
			skipelement(p);
			nextstmt = p;
			return;
		}
	}

	// search for the next ENDIF and pass control to the following line
	i = 1;
	p = nextstmt;

	while (1)
	{
		p = GetNextCommand(p, NULL, (unsigned char *)"No matching ENDIF");
		CommandToken tkn = commandtbl_at(p);
		if (tkn == cmdIF)
		{
			// found a nested IF command, we now need to determine if it is a single or multiline IF
			// search for a THEN, then check if only white space follows.  If so, it is multiline.
			tp = p + sizeof(CommandToken);
			while (*tp && *tp != tokenTHEN)
				tp++;
			if (*tp)
				tp++; // step over the THEN
			skipspace(tp);
			if (*tp == 0 || *tp == '\'') // yes, only whitespace follows
				i++;					 // count it as a nested IF
		}
		if (tkn == cmdENDIF || tkn == cmdEND_IF)
			i--; // found an ENDIF so decrement our nested counter
		if (i == 0)
			break; // found our matching ENDIF stmt
	}
	// found a matching ENDIF.  Step over it and continue with the statement after it
	skipelement(p);
	nextstmt = p;
}
void do_end(bool ecmd)
{
	if (ecmd)
		THREADS_STOP(); // END, actual or implied: no other thread runs from here on (Thread.c; not an error's
						// do_end, whose landing lists where each thread was)
	ConsoleRedirect = 0; // a Ctrl-C in LIST ALL #n etc: what follows is for the console
	ContextBack();		 // an error or a Ctrl-C in EDIT FILE: the program's variables
#ifdef rp2350
	// On runtime error termination, abort steppers to a safe state.
	// Keeps the 100kHz IRQ running and preserves axis configuration.
	// Leaves the system in TEST mode, drivers disabled, spindle off, buffer cleared,
	// and position unknown (requires G28 or STEPPER POSITION + STEPPER RUN).
	void stepper_abort_to_safe_state_on_error(void);
	if (MMerrno != 0)
		stepper_abort_to_safe_state_on_error();
#endif

	DMAPairStop(dma_rx_chan, dma_rx_chan2);
	DMAPairStop(dma_tx_chan, dma_tx_chan2);
	DMAPairStop(ADC_dma_chan, ADC_dma_chan2);
#ifdef PICOMITE
	if (mergerunning)
	{
		multicore_fifo_push_blocking(0xFF);
		mergerunning = false;
		busy_wait_ms(100);
	}
#endif
	if (Option.SerialConsole)
		while (ConsoleTxBufHead != ConsoleTxBufTail)
			routinechecks();
#ifndef USBKEYBOARD
	// fflush(stdout);
	tud_cdc_write_flush();
#endif
	if (ecmd)
	{
		getcsargs(&cmdline, 1);
		if (argc == 1)
		{
			if (FindSubFun((unsigned char *)"MM.END", 0) >= 0 && checkstring(argv[0], (unsigned char *)"NOEND") == NULL)
			{
				LiveFromHere(); // (END does not go back to the SUB or FUNCTION it is in)
				ExecuteProgram((unsigned char *)"MM.END\0");
				if (Option.SerialConsole)
					while (ConsoleTxBufHead != ConsoleTxBufTail)
						routinechecks();
#ifndef USBKEYBOARD
				// fflush(stdout);
				tud_cdc_write_flush();
#endif
				memset(inpbuf, 0, STRINGSIZE);
			}
			else if (checkstring(argv[0], (unsigned char *)"NOEND") == NULL)
			{
				// Not "NOEND": treat the argument as a command string to run
				// after the program finishes. ("END noend" with no MM.END sub
				// is benign and simply falls through to a clean end.)
				unsigned char *cmd_args = (unsigned char *)"";
				cmd_args = getCstring(argv[0]);
				void *ptr = findvar((unsigned char *)"MM.ENDLINE$", T_STR | V_NOFIND_NULL);
				if (ptr == NULL)
					ptr = findvar((unsigned char *)"MM.ENDLINE$", V_FIND | V_DIM_VAR);
				strcpy(ptr, (char *)cmd_args); // *** THW 16/4/23
				CtoM(ptr);
			}
		}
		else if (FindSubFun((unsigned char *)"MM.END", 0) >= 0)
		{
			LiveFromHere();
			ExecuteProgram((unsigned char *)"MM.END\0");
			if (Option.SerialConsole)
				while (ConsoleTxBufHead != ConsoleTxBufTail)
					routinechecks();
#ifndef USBKEYBOARD
			// fflush(stdout);
			tud_cdc_write_flush();
#endif
			memset(inpbuf, 0, STRINGSIZE);
		}
	}
	if (!(MMerrno == 16))
		hw_clear_bits(&watchdog_hw->ctrl, WATCHDOG_CTRL_ENABLE_BITS);
	irq_set_enabled(DMA_IRQ_1, false);
	for (int i = 0; i < NBRSETTICKS; i++)
	{
		TickPeriod[i] = 0;
		TickTimer[i] = 0;
		TickInt[i] = NULL;
		TickActive[i] = 0;
	}
	IntReady.any = 0;
	InterruptReturn = NULL;
	KeyInterrupt = NULL; // ON KEY k ends with the program, as SETTICK does: left armed, the prompt swallowed key k
	Keycomplete = false;
	memset(inpbuf, 0, STRINGSIZE);
	CloseAudio(1);
	// What the COM ports still have to send goes before they close, whatever ended the program (END, its
	// last line, an error, CHAIN, MM.END's own output included), as the Micromite's END left it to go. A
	// Ctrl-C ends at once (CheckAbort sets AbortEnd), and one pressed during this wait drops the rest, so the
	// consoles a Ctrl-C can come from are polled here as CheckAbort polls them. COM1/COM2 send at their baud
	// rate, so their wait is at most 256 bytes long: 8.5 s at 300 baud. MMAbort is left set: the prompt
	// clears it, and after CHAIN it stops the next program.
	if (!AbortEnd)
	{
		for (int i = 1; i <= MAXOPENFILES; i++)
			if (FileTable[i].com != 0 && FileTable[i].com <= MAXCOMPORTS)
				while (SerialTxStatus(FileTable[i].com) && !MMAbort)
				{
#ifdef PICOMITEWEB
					if (WIFIconnected || WebScanActive || WifiJoining)
						ProcessWeb(1);
#endif
					ProcessBT();
					routinechecks();
				}
	}
	AbortEnd = false;
	CloseAllFiles();
	ADCStop(); // (ADC RUN's DMA went on into its arrays)
	WatchdogSet = false;
	WDTimer = 0;
	hw_clear_bits(&watchdog_hw->ctrl, WATCHDOG_CTRL_ENABLE_BITS);
	_excep_code = 0;
	multi = false;
	WAVInterrupt = NULL;
	WAVcomplete = 0;
	if (g_myrand)
		FreeMemory((void *)g_myrand);
	g_myrand = NULL;
	OptionConsole = 3;
#ifdef PICOMITEVGA
	int mode = DISPLAY_TYPE - SCREENMODE1 + 1;
	setmode(mode, false);
#endif
	SSPrintString("\033[?25h"); // in case application has turned the cursor off
	SSPrintString("\033[97;40m");
#ifdef PICOMITEWEB
	close_tcpclient();
	tftp_client_stop(); // a WEB TFTP transfer that an error or Ctrl-C ended: its socket and file
#endif
#ifndef USBKEYBOARD
	if (mouse0 == false && Option.MOUSE_CLOCK)
		initMouse0(0); // see if there is a mouse to initialise
#endif
#if PICOMITERP2350
	if (Option.DISPLAY_TYPE >= NEXTGEN)
		Option.Refresh = 1;
#endif
}

static void perf_print(const char *s, int *cnt)
{
	MMPrintString((char *)s);
	for (const char *p = s; *p; p++)
		if (*p == '\n')
			(*cnt)++;
	if (!ConsoleRedirect && *cnt >= Option.Height - overlap)
	{
		clearrepeat();
		MMPrintString("PRESS ANY KEY ...");
		MMgetchar();
		MMPrintString("\r                 \r");
		if (Option.DISPLAY_CONSOLE)
		{
			ClearScreen(gui_bcolour);
			CurrentX = 0;
			CurrentY = 0;
		}
		*cnt = 2;
	}
}

/* The PC sampler's tables (OPTION PROFILING ON, SAMPLE): every sampled PC
   with its count, busiest first, then the busiest program lines.  The PCs
   are raw addresses - a host script resolves them against the build's ELF. */
static void PcsReport(int *cnt)
{
	char buf[80];
	PcsStop();
	if (g_pcs_pc == NULL)
		return;
	snprintf(buf, sizeof(buf), "[PCS] samples=%u dropped=%u dropped_line=%u entries=%u\r\n",
			 (unsigned)g_pcs_samples, (unsigned)g_pcs_dropped, (unsigned)g_pcs_dropped_line, (unsigned)g_pcs_size);
	perf_print(buf, cnt);
	for (int rank = 0; rank < (int)g_pcs_size; rank++)
	{
		uint32_t best = 0;
		int bi = -1;
		for (int k = 0; k < (int)g_pcs_size; k++)
			if (g_pcs_pc[k].n > best)
			{
				best = g_pcs_pc[k].n;
				bi = k;
			}
		if (bi < 0)
			break;
		snprintf(buf, sizeof(buf), "[PCS] %08x %u\r\n", (unsigned)g_pcs_pc[bi].key, (unsigned)best);
		perf_print(buf, cnt);
		g_pcs_pc[bi].n = 0;
	}
	for (int rank = 0; rank < 40; rank++)
	{
		uint32_t best = 0;
		int bi = -1;
		for (int k = 0; k < (int)g_pcs_size; k++)
			if (g_pcs_line[k].n > best)
			{
				best = g_pcs_line[k].n;
				bi = k;
			}
		if (bi < 0)
			break;
		unsigned char *lp = (unsigned char *)g_pcs_line[bi].key;
		int ln = (lp >= ProgMemory && lp < ProgMemory + MAX_PROG_SIZE) ? CountLines(lp) + 1 : -1; // (the editor's number; -1: the library)
		snprintf(buf, sizeof(buf), "[PCSLINE] %d %u\r\n", ln, (unsigned)best);
		perf_print(buf, cnt);
		g_pcs_line[bi].n = 0;
	}
}

void cmd_end(void)
{
	RamLibRelease(); /* a RAM library is the program's: END gives the flash library back */
	// ---- Performance counter report (gated by OPTION PROFILING ON) -----
	if (g_option_profiling)
	{
		int list_cnt = 2;
		extern uint32_t *g_perf_cmdcount;
		extern uint32_t g_perf_usercmd_count;
		extern uint32_t g_perf_findvar_calls;
		extern uint32_t g_perf_findvar_locals;
		extern uint32_t g_perf_findvar_globals;
		extern uint64_t g_perf_start_us;
		extern int g_localpeak;
#define PERF_CMDTOKEN_MAX 1024
		uint64_t elapsed_us = time_us_64() - g_perf_start_us;
		uint64_t total_cmds = g_perf_usercmd_count;
		for (int k = 0; k < PERF_CMDTOKEN_MAX; k++)
			total_cmds += g_perf_cmdcount[k];
		char buf[200];
		unsigned resolved = g_perf_findvar_locals + g_perf_findvar_globals;
		unsigned local_pct = resolved ? (unsigned)((uint64_t)g_perf_findvar_locals * 100 / resolved) : 0;
		unsigned global_pct = resolved ? (unsigned)((uint64_t)g_perf_findvar_globals * 100 / resolved) : 0;
		snprintf(buf, sizeof(buf),
				 "\r\n[PERF] elapsed=%llu us  statements=%llu  findvar=%u (locals=%u [%u%%] globals=%u [%u%%])  user_subs=%u  local_peak=%d/%d\r\n",
				 (unsigned long long)elapsed_us,
				 (unsigned long long)total_cmds,
				 (unsigned)g_perf_findvar_calls,
				 (unsigned)g_perf_findvar_locals, local_pct,
				 (unsigned)g_perf_findvar_globals, global_pct,
				 (unsigned)g_perf_usercmd_count,
				 g_localpeak, GetLocalVarHashSize()); // (the local stack's high-water mark, of its size)
		perf_print(buf, &list_cnt);
		// Find and print the top-20 most-executed builtin commands.
		perf_print("[PERF] top commands by dispatch count:\r\n", &list_cnt);
		for (int rank = 0; rank < 20; rank++)
		{
			uint32_t best = 0;
			int best_idx = -1;
			for (int k = 0; k < PERF_CMDTOKEN_MAX; k++)
			{
				if (g_perf_cmdcount[k] > best)
				{
					best = g_perf_cmdcount[k];
					best_idx = k;
				}
			}
			if (best_idx < 0 || best == 0)
				break;
			snprintf(buf, sizeof(buf), "  %10u  %s\r\n",
					 (unsigned)best, (const char *)commandname(best_idx));
			perf_print(buf, &list_cnt);
			g_perf_cmdcount[best_idx] = 0; // consume so next iteration finds the next
		}

		// Top-20 user SUB/FUNCTIONs by inclusive wall-clock time.
		{
			extern uint32_t *g_perf_subcall_count;
			extern unsigned char *subfun[];
			int any = 0;
			for (int k = 0; k < MAXSUBFUN; k++)
				if (g_perf_subcall_count[k])
				{
					any = 1;
					break;
				}
			if (any)
			{
				extern uint64_t *g_perf_subexcl_us;
				/* Snapshot exclusive (self) time into a scratch array so we
				 * can zero-out the "best" each iteration without losing the
				 * inclusive time / call counts used for the per-row report. */
				uint64_t *scratch_us = (uint64_t *)GetMemory(MAXSUBFUN * sizeof(uint64_t));
				memcpy(scratch_us, g_perf_subexcl_us, MAXSUBFUN * sizeof(uint64_t));

				perf_print("[PERF] top SUBs by exclusive (self) time:\r\n", &list_cnt);
				perf_print("       self_us    incl_us     calls   self_us/call  name\r\n", &list_cnt);
				for (int rank = 0; rank < 20; rank++)
				{
					uint64_t best = 0;
					int best_idx = -1;
					for (int k = 0; k < MAXSUBFUN; k++)
					{
						if (scratch_us[k] > best)
						{
							best = scratch_us[k];
							best_idx = k;
						}
					}
					if (best_idx < 0 || best == 0)
						break;
					char nm[MAXVARLEN + 1];
					nm[0] = 0;
					if (subfun[best_idx] != NULL)
					{
						unsigned char *sp = subfun[best_idx] + sizeof(CommandToken);
						int j;
						skipspace(sp);
						CopyName(sp, (unsigned char *)nm, &j);
					}
					uint32_t calls = g_perf_subcall_count[best_idx];
					unsigned long long incl = (unsigned long long)g_perf_subtime_us[best_idx];
					unsigned long long per_call = calls ? (best / calls) : 0;
					snprintf(buf, sizeof(buf),
							 "  %12llu  %10llu  %8u  %12llu  %s\r\n",
							 (unsigned long long)best, incl, (unsigned)calls,
							 per_call, nm[0] ? nm : "(unknown)");
					perf_print(buf, &list_cnt);
					scratch_us[best_idx] = 0;
				}

				perf_print("[PERF] top SUBs by call count:\r\n", &list_cnt);
				for (int rank = 0; rank < 20; rank++)
				{
					uint32_t best = 0;
					int best_idx = -1;
					for (int k = 0; k < MAXSUBFUN; k++)
					{
						if (g_perf_subcall_count[k] > best)
						{
							best = g_perf_subcall_count[k];
							best_idx = k;
						}
					}
					if (best_idx < 0 || best == 0)
						break;
					char nm[MAXVARLEN + 1];
					nm[0] = 0;
					if (subfun[best_idx] != NULL)
					{
						unsigned char *sp = subfun[best_idx] + sizeof(CommandToken);
						int j;
						skipspace(sp);
						CopyName(sp, (unsigned char *)nm, &j);
					}
					snprintf(buf, sizeof(buf), "  %10u  %s\r\n",
							 (unsigned)best, nm[0] ? nm : "(unknown)");
					perf_print(buf, &list_cnt);
					g_perf_subcall_count[best_idx] = 0;
				}
				FreeMemorySafe((void **)&scratch_us);
			}
		}
		PcsReport(&list_cnt);
	}
#ifdef MMBASIC_FM
	int relaunch_fm = fm_program_launched_from_fm;
	fm_program_launched_from_fm = 0;
	do_end(true);
	if (relaunch_fm)
	{
		fm_program_launched_from_fm = 1;
		CurrentLinePtr = NULL;
		cmdline = (unsigned char *)"";
	}
#else
	do_end(true);
#endif
	longjmp(mark, 1); // jump back to the input prompt
}
extern unsigned int mmap[HEAP_MEMORY_SIZE / PAGESIZE / PAGESPERWORD];
extern unsigned int psmap[PSMAPWORDS];
extern int g_hashlistpointer;
extern int g_StrTmpIndex;
extern bool g_TempMemoryIsChanged;
/***********************************************************************************************
 SAVE CONTEXT and LOAD CONTEXT, and CHAIN and EDIT FILE, which put the variables aside in the same way

 The heap has more in it than the program's variables: the open files, BLIT, SPRITE and COM buffers, the GUI's texts,
 the modules (SQL, PLAY TTS), a web server's requests... C pointers all over the firmware know where those are, and an
 interrupt can be using one, so they are not the context's: they stay as and where they are, whatever comes back round
 them. The copy has the whole heap, but its map of the pages in use has only the blocks that are the program's own
 (CtxOwns), and only those come back. (The map had them all once: LOAD CONTEXT then put back what a file, a sprite or a
 database had been at the SAVE, over what it was now, and what had been made since lost its memory to a variable.)

 If something made since the SAVE is now where a variable has to go, LOAD CONTEXT is an error, before anything has
 changed. CHAIN and EDIT FILE have nothing like that which matters: it loses its place.
***********************************************************************************************/
static unsigned char *CtxFont; // LOAD FONT's font at the SAVE
static uint32_t CtxProgram;	   // and which program it was (ProgramStamp): the next two tables are that one's
#ifdef STRUCTENABLED
#define CTXSTRUCTS(X) X(g_structtbl) X(g_structcnt)
#else
#define CTXSTRUCTS(X)
#endif
// where the program is: only EDIT FILE's way back needs these (LOAD CONTEXT leaves the calls and the loops as they are)
#define CTXPLACE(X) X(g_LocalIndex) X(gosubstack_main) X(g_forindex) X(g_doindex) X(g_forstack_main) X(g_dostack_main) X(ContinuePoint)
// and what it has: g_slotrec the last, before the heap, with the records it points to
#define CTXVARS(X)                                                                                               \
	X(CtxFont) X(CtxProgram) X(iftab) X(iftab_count) X(iftab_capacity) X(iftab_lib_count) CTXSTRUCTS(X)          \
	X(g_StrTmpIndex) X(g_TempMemoryIsChanged) X(g_StrTmp_main) X(g_StrTmpLocalIndex_main) X(g_OptionBase)        \
	X(g_DimUsed) X(maxlocalvars) X(maxglobalvars) X(g_varcnt) X(g_Globalvarcnt) X(g_Localvarcnt) X(g_hashlistpointer) X(g_hashlist_main)          \
	X(g_varmem) X(g_slotrec)
#define CTXITEM(v) {(void *)&v, sizeof(v)},
#define CTXSIZE(v) +sizeof(v)
#define CTXONE(v) +1
static const struct
{
	void *p;
	uint32_t n;
} CtxItem[] = {CTXPLACE(CTXITEM) CTXVARS(CTXITEM)};
#define CTXPLACES (0 CTXPLACE(CTXONE))
// where each part of the copy is, from its start: the items, the heap, its map and, with PSRAM, that one's map
#define CTX_HEAP (0 CTXPLACE(CTXSIZE) CTXVARS(CTXSIZE))
#define CTX_MAP (CTX_HEAP + heap_memory_size)
#define CTX_PSMAP (CTX_MAP + sizeof(mmap))
#define CTX_FILE_BYTES (CTX_PSMAP + 4) // the file /.vars: its last word is the mark
static lfs_file_t *CtxFile;			   // it, open, or NULL: the copy is in the PSRAM
bool CtxCleared = false;			   // the arrays in PSRAM are there still, with no variable: SAVE CONTEXT CLEAR left them
#if defined(rp2350)
/* There it is the 384 KB at the base of the reserve, immediately under RAM slot 1, and nothing else checked that it
   fits - an overflow would run into that slot in silence.  heap_memory_size is a variable, but the only paths that
   change it are the boot-time resolution resizes, which trade heap for a bigger framebuffer and so only ever shrink
   it; HEAP_MEMORY_SIZE is therefore its ceiling. */
#define CONTEXT_BYTES 0x60000 // (the 384 KB under RAM slot 1; the last word is the mark)
_Static_assert(CTX_HEAP + HEAP_MEMORY_SIZE + sizeof(mmap) + sizeof(psmap) <= CONTEXT_BYTES - 4,
			   "the SaveContext image no longer fits below the RAM slots");
/* A chunk of variables' records in PSRAM (GetVarMemory puts one there when
   the SRAM heap is full) is not in the heap's copy, and the program can go on
   to use its records again (SAVE CONTEXT CLEAR, CHAIN), so its 2 KB follow the
   maps: each global chunk, then each local one, in g_varmem's order,
   which RestoreContext has put back before it copies them.  save: the chunks
   to p, else from p.  Returns the chunks in PSRAM. */
static int MIPS16 ContextPSChunks(uint8_t *p, bool save)
{
	int k, n = 0;
	const int bytes = VARCHUNK * sizeof(struct s_vartbl);
	const int nl = sizeof(g_varmem.lchunk) / sizeof(g_varmem.lchunk[0]);
	for (k = 0; k < g_varmem.chunks + nl; k++)
	{
		uint8_t *c = (uint8_t *)(k < g_varmem.chunks ? g_varmem.chunk[k] : g_varmem.lchunk[k - g_varmem.chunks]);
		if (c == NULL || c < (uint8_t *)PSRAMbase || c >= (uint8_t *)PSRAMbase + PSRAMsize)
			continue; // none, or in the SRAM heap (the heap's copy holds it)
		n++;
		if (p == NULL)
			continue; // (counting)
		if (save)
			memcpy(p, c, bytes);
		else
			memcpy(c, p, bytes);
		p += bytes;
	}
	return n;
}
#endif
// n bytes of the copy, from at
static void MIPS16 CtxRead(uint32_t at, void *to, int n)
{
#if defined(rp2350)
	if (CtxFile == NULL)
	{
		memcpy(to, (uint8_t *)PSRAMbase + PSRAMsize + at, n);
		return;
	}
#endif
	lfs_file_seek(&lfs, CtxFile, at, LFS_SEEK_SET);
	lfs_file_read(&lfs, CtxFile, to, n);
}
// the next n bytes of it: false if there is no room
static bool MIPS16 CtxWrite(uint32_t *at, const void *from, int n)
{
#if defined(rp2350)
	if (CtxFile == NULL)
	{
		memcpy((uint8_t *)PSRAMbase + PSRAMsize + *at, from, n);
		*at += n;
		return true;
	}
#endif
	return lfs_file_write(&lfs, CtxFile, from, n) == n;
}
// its mark: of this firmware, whose memory is laid out as it was
static uint32_t MIPS16 CtxMark(void)
{
	return 0x5B000000 ^ (uint32_t)MMHeap ^ ((uint32_t)&g_varmem << 3) ^ heap_memory_size;
}
// is the block at p the program's own, which it has again after LOAD CONTEXT
static bool MIPS16 CtxOwns(const void *p)
{
#ifdef STRUCTENABLED
	for (int i = 0; i < MAX_STRUCT_TYPES; i++)
		if (p == g_structtbl[i])
			return true;
#endif
#ifndef PICOMITEMIN
	if (p == LoadedFont)
		return true;
#endif
	return p == iftab || VarOwns(p);
}
#define CTXPAGE(m, p) ((m)[(p) >> 2] >> ((p) & 3) * PAGEBITS & 3) // page p's bits in map m
enum
{
	CTX_OWN,   // m keeps only the program's own blocks
	CTX_CHECK, // can every block that is not the program's stay where it is? (a page of it that s has in use: no)
	CTX_LOSE   // those that cannot go from m
};
// each block of the heap at base, whose pages in use are in the map m; s: the saved one. A block of the PSRAM that is the
// same in both is a variable's: SAVE CONTEXT CLEAR leaves those, because their contents are not in the copy
static bool MIPS16 CtxWalk(uint8_t *m, const uint8_t *s, uint32_t base, uint32_t pages, int op)
{
	uint32_t p, q, k;
	bool over, same;
	for (p = 0; p < pages; p = q)
	{
		q = p + 1;
		if (!(p & 3) && m[p >> 2] == 0)
			q = p + 4;
		if (!(CTXPAGE(m, p) & PUSED))
			continue;
		over = false;
		same = s != NULL && (p == 0 || CTXPAGE(s, p - 1) != PUSED);
		for (k = p; s != NULL; k++)
		{
			if (CTXPAGE(s, k))
				over = true;
			if (CTXPAGE(s, k) != CTXPAGE(m, k))
				same = false;
			if (CTXPAGE(m, k) != PUSED || k + 1 == pages)
				break;
		}
		while (CTXPAGE(m, q - 1) == PUSED && q < pages)
			q++;
		if (op == CTX_CHECK)
		{
			void *a = (void *)(base + p * PAGESIZE);
#ifndef PICOMITEMIN
			if (a == CtxFont)
				same = false; // (LOAD FONT's: another one frees it)
#endif
			if (over && !(same && base != (uint32_t)MMHeap && CtxCleared) && !CtxOwns(a))
				return false;
		}
		else if (op == CTX_LOSE ? over : !CtxOwns((void *)(base + p * PAGESIZE)))
			for (k = p; k < q; k++)
				m[k >> 2] &= ~(3 << (k & 3) * PAGEBITS);
	}
	return true;
}
// where the item at p is in the copy
static uint32_t MIPS16 CtxAt(const void *p)
{
	uint32_t at = 0;
	for (int i = 0; CtxItem[i].p != p; i++)
		at += CtxItem[i].n;
	return at;
}
// which variable the address p is in, and where: another number for another one, 0 for none
static uint32_t MIPS16 CtxVar(const void *p)
{
	int slot = p == NULL ? -1 : VarAt(p);
	if (slot < 0)
		return 0;
	uint32_t h = ((uint32_t)VREC(slot) ^ (uint32_t)VarData(VREC(slot)) << 7) | 1;
	for (int i = 0; i < (int)offsetof(struct s_vartbl, val); i++)
		h = h * 31 + ((uint8_t *)VREC(slot))[i];
	return h | 1;
}
// the variable in slot is the same one in the copy, in the same place
static bool MIPS16 CtxSame(int slot)
{
	struct s_vartbl *r = VREC(slot), *was, rec;
	CtxRead(CtxAt(&g_slotrec) + slot * sizeof(r), &was, sizeof(was));
	if (was != r || (uint32_t)r - (uint32_t)MMHeap >= heap_memory_size)
		return false;
	CtxRead(CTX_HEAP + (uint32_t)r - (uint32_t)MMHeap, &rec, sizeof(rec));
	if (memcmp(&rec, r, VAR_INLINE_STR(r) ? offsetof(struct s_vartbl, dimtbl) : offsetof(struct s_vartbl, val)))
		return false;
	return VarData(r) == NULL || rec.val.s == r->val.s;
}
void MIPS16 SaveContext(void)
{
	uint8_t own[sizeof(mmap)];
	uint32_t at = 0, mark = CtxMark();
	bool good = true;
	lfs_file_t file;
	/* (the file's buffer is not littlefs's own, which is a page of the heap on some builds (LfsBuffer): the heap's copy had
	   it as in use, and putting the heap back wrote over it, or gave back a page that was an array's) */
	struct lfs_file_config cfg = {0};
	CtxFile = NULL;
#if defined(rp2350)
	/* before anything changes: the chunks of records in PSRAM must fit after
	   the maps (only a program whose arrays filled the SRAM heap has any) */
	if (PSRAMsize && CTX_PSMAP + sizeof(psmap) + ContextPSChunks(NULL, true) * VARCHUNK * sizeof(struct s_vartbl) > CONTEXT_BYTES - 4)
		error("Not enough room to save the context: % chunks of variables are in PSRAM", ContextPSChunks(NULL, true));
	if (!PSRAMsize)
#endif
	{
		struct lfs_info info = {0};
		lfs_stat(&lfs, "/.vars", &info);
		if (info.type == LFS_TYPE_REG)
			lfs_remove(&lfs, "/.vars");
		if ((int)CTX_FILE_BYTES >= Option.FlashSize - FlashStoreStart - lfs_fs_size(&lfs) * 4096)
			error("Not enough free space on A: drive: % needed", (int)CTX_FILE_BYTES);
		cfg.buffer = malloc(256);
		if (cfg.buffer == NULL || lfs_file_opencfg(&lfs, &file, "/.vars", LFS_O_RDWR | LFS_O_CREAT, &cfg) < 0)
		{
			free(cfg.buffer);
			error("Cannot save the context");
		}
		CtxFile = &file;
	}
	CloseAudio(1);
	ClearTempMemory();
	CtxProgram = ProgramStamp;
	CtxCleared = false;
#ifndef PICOMITEMIN
	CtxFont = LoadedFont;
#endif
	for (int i = 0; i < sizeof(CtxItem) / sizeof(CtxItem[0]); i++)
		good &= CtxWrite(&at, CtxItem[i].p, CtxItem[i].n);
	good &= CtxWrite(&at, MMHeap, heap_memory_size);
	memcpy(own, mmap, sizeof(mmap));
	CtxWalk(own, NULL, (uint32_t)MMHeap, heap_memory_size / PAGESIZE, CTX_OWN);
	good &= CtxWrite(&at, own, sizeof(own));
#if defined(rp2350)
	if (PSRAMsize)
	{
		uint8_t *p = (uint8_t *)PSRAMbase + PSRAMsize;
		CtxWrite(&at, psmap, sizeof(psmap));
		CtxWalk(p + CTX_PSMAP, NULL, PSRAMbase, PSRAMsize / PAGESIZE, CTX_OWN);
		ContextPSChunks(p + at, true); // (checked above to fit)
		*(uint32_t *)(p + CONTEXT_BYTES - 4) = mark;
		return;
	}
#endif
	good &= CtxWrite(&at, &mark, 4);
	good &= lfs_file_close(&lfs, &file) >= 0;
	CtxFile = NULL;
	free(cfg.buffer);
	if (!good)
	{
		lfs_remove(&lfs, "/.vars"); // (part of a context cannot be put back)
		error("Cannot save the context"); // (so SAVE CONTEXT CLEAR deletes nothing)
	}
}
// CLEAR in a program, and SAVE CONTEXT CLEAR: the variables go, and the calls and the loops go on (LOAD CONTEXT gives the
// loops their variables back: they went too, and a LOAD CONTEXT in the loop found that its NEXT had none)
void MIPS16 ClearVarsOnly(bool all)
{
	const int level = g_LocalIndex, fors = g_forindex, dos = g_doindex;
	ClearVars(0, all);
	if (CurrentLinePtr == NULL)
		return;
	g_LocalIndex = level, g_forindex = fors, g_doindex = dos;
	for (int i = 0; i < fors; i++)
		g_forstack[i].var = NULL;
	for (int i = 0; i < dos; i++)
		g_dostack[i].fast_state = DOFAST_UNTRIED;
}
void MIPS16 SaveContextClear(void)
{
	SaveContext();
	CtxCleared = true;
	ClearVarsOnly(false);
}
// The block at *at, if it is where a variable has to go, is moved to where nothing is, now or in the copy (whose map is was);
// false: there is no such place. Only for those that a program has no way to close, and that nothing but *at points to
static bool MIPS16 CtxMove(void **at, const uint8_t *was)
{
	const struct
	{
		uint8_t *map;
		const uint8_t *was;
		uint32_t base, pages;
	} heap[] = {
		{(uint8_t *)mmap, was, (uint32_t)MMHeap, heap_memory_size / PAGESIZE},
#if defined(rp2350)
		{(uint8_t *)psmap, (uint8_t *)PSRAMbase + PSRAMsize + CTX_PSMAP, PSRAMbase, PSRAMsize / PAGESIZE},
#endif
	};
	uint32_t p, k, n;
	void *to;
	if (*at == NULL || (n = MemSize(*at) / PAGESIZE) == 0)
		return true;
	for (int h = 0; h < sizeof(heap) / sizeof(heap[0]); h++)
	{
		p = ((uint32_t)*at - heap[h].base) / PAGESIZE;
		if (p >= heap[h].pages)
			continue;
		for (k = 0; k < n && !CTXPAGE(heap[h].was, p + k); k++)
			;
		if (k == n)
			return true;
	}
	for (int h = 0; h < sizeof(heap) / sizeof(heap[0]); h++)
	{
		for (k = 0, p = heap[h].pages; k < n && p-- > 0;)
			k = CTXPAGE(heap[h].map, p) || CTXPAGE(heap[h].was, p) ? 0 : k + 1;
		if (k < n)
			continue;
		to = (void *)(heap[h].base + p * PAGESIZE);
		for (; k > 0; k--, p++)
			heap[h].map[p >> 2] |= (k == 1 ? PUSED | PLAST : PUSED) << (p & 3) * PAGEBITS;
		memcpy(to, *at, n * PAGESIZE);
		FreeMemory(*at);
		HeapHintsReset();
		*at = to;
		return true;
	}
	return false;
}
static bool MIPS16 CtxMakeRoom(const uint8_t *was)
{
	bool good;
	extern struct bbcstate *bbc;
	good = CtxMove((void **)&g_myrand, was);	   // MATH(RAND)
	good &= CtxMove((void **)&ds18b20Timers, was); // TEMPR START
	good &= CtxMove((void **)&bbc, was);		   // PLAY BBC's envelopes (the sound has stopped)
#ifdef HAS_TURTLE
	extern void **TurtleBlock(int i);
	good &= CtxMove(TurtleBlock(0), was);
	if (TurtleBlock(1) != NULL)
		good &= CtxMove(TurtleBlock(1), was);
#endif
#if defined(PICOMITEVGA) || defined(GUICONTROLS)
	extern uint8_t *cursor_save_buf;
	good &= CtxMove((void **)&cursor_save_buf, was);
#endif
#ifdef PICOMITEWEB
	for (int i = 0; TCPstate != NULL && i < MaxPcb; i++)
		good &= CtxMove((void **)&TCPstate->buffer_recv[i], was); // a request that came
#endif
	return good;
}
// what LOAD CONTEXT must not do now, or NULL
static const char *MIPS16 CtxRefused(uint8_t *was)
{
	const char *by;
	if (AnyKept())
		for (int i = 0; i < MAXVARS; i++)
			if ((by = KeptIn(i)) != NULL && !CtxSame(i))
				return by;
	if (!CtxWalk((uint8_t *)mmap, was, (uint32_t)MMHeap, heap_memory_size / PAGESIZE, CTX_CHECK))
		return "";
#if defined(rp2350)
	if (PSRAMsize && !CtxWalk((uint8_t *)psmap, (uint8_t *)PSRAMbase + PSRAMsize + CTX_PSMAP, PSRAMbase, PSRAMsize / PAGESIZE, CTX_CHECK))
		return "";
#endif
	return NULL;
}
void MIPS16 RestoreContext(int mode)
{
	uint8_t was[sizeof(mmap)]; // the heap's map in the copy
	uint32_t at = 0, mark = 0, p, q;
	const bool load = mode == CONTEXT_LOAD || mode == CONTEXT_KEEP;
	const int level = g_LocalIndex, fors = g_forindex, dos = g_doindex;
	int calls = 0; // how many of the calls that are open now were open at the SAVE
	uint32_t var[MAXFORLOOPS + 1];
	const char *by = NULL;
	bool room = true;
	lfs_file_t file;
	struct lfs_file_config cfg = {0};
	CloseAudio(1);
	CtxFile = NULL;
#if defined(rp2350)
	if (PSRAMsize)
		CtxRead(CONTEXT_BYTES - 4, &mark, 4);
	else
#endif
	{
		struct lfs_info info = {0};
		lfs_stat(&lfs, "/.vars", &info);
		if (info.type == LFS_TYPE_REG && info.size == CTX_FILE_BYTES && (cfg.buffer = malloc(256)) != NULL &&
			lfs_file_opencfg(&lfs, &file, "/.vars", LFS_O_RDONLY, &cfg) >= 0)
		{
			CtxFile = &file;
			CtxRead(CTX_PSMAP, &mark, 4);
		}
	}
	if (mark != CtxMark())
		by = " "; // (none, or another firmware's, whose memory is laid out in another way)
	else
	{
		CtxRead(CTX_MAP, was, sizeof(was));
		SymBindFree(); // (it and the index of names are made again below)
		if (load)
			room = CtxMakeRoom(was); // (before the index goes: what is moved must not have its place)
		NameIndexFree();
		if (load && (by = CtxRefused(was)) != NULL)
		{
			SymBindInit();
			NameIndexRebuild();
		}
	}
	if (by == NULL)
	{
		for (int i = 0; load && i < fors; i++)
			var[i] = CtxVar(g_forstack[i].var);
#if defined(rp2350) && !defined(PICOMITEMIN)
		unsigned char *font = LoadedFont;
#endif
		// the program's own blocks go, and what else there is stays
		ClearVars(0, true);
		HeapReleaseForBuffer();
#ifdef STRUCTENABLED
		StructTableFree();
#endif
		CtxWalk((uint8_t *)mmap, was, (uint32_t)MMHeap, heap_memory_size / PAGESIZE, CTX_LOSE); // (none, in LOAD CONTEXT)
		for (int i = 0; i < sizeof(CtxItem) / sizeof(CtxItem[0]); at += CtxItem[i++].n)
			if (mode == CONTEXT_BACK || i >= CTXPLACES)
				CtxRead(at, CtxItem[i].p, CtxItem[i].n);
#ifdef USE_THREADS
		LocalLimit = maxlocalvars; // (another program's OPTION LOCAL VARIABLES came with its variables)
#endif
		for (p = 0; p < heap_memory_size / PAGESIZE; p = q)
		{
			for (q = p; q < heap_memory_size / PAGESIZE && CTXPAGE(was, q); q++)
				;
			if (q > p)
				CtxRead(CTX_HEAP + p * PAGESIZE, MMHeap + p * PAGESIZE, (q - p) * PAGESIZE);
			else
				q++;
		}
		for (p = 0; p < sizeof(mmap); p++)
			((uint8_t *)mmap)[p] |= was[p];
#if defined(rp2350)
		if (PSRAMsize)
		{
			uint8_t *c = (uint8_t *)PSRAMbase + PSRAMsize;
			CtxWalk((uint8_t *)psmap, c + CTX_PSMAP, PSRAMbase, PSRAMsize / PAGESIZE, CTX_LOSE);
			for (p = 0; p < PSRAMsize / PAGESIZE / 4; p++)
				((uint8_t *)psmap)[p] |= c[CTX_PSMAP + p];
			ContextPSChunks(c + CTX_PSMAP + sizeof(psmap), false); // (the chunks g_varmem, now put back, has in PSRAM)
			if (!load)
				memset(c + CONTEXT_BYTES - 4, 0, 4); // (SAVE CONTEXT's, if there was one, has gone)
		}
#endif
		HeapHintsReset(); // the page maps have changed
		LocalTopRestore(); /* the local stack's height, from the restored list (P6 F2) */
		if (load)
		{
			unsigned char *back;
			CtxRead(CtxAt(&g_LocalIndex), &p, 4);
			for (; calls < level && calls < p; calls++)
			{
				CtxRead(CtxAt(gosubstack_main) + calls * 4, &back, 4);
				if (calls < gosubindex && back != gosubstack[calls])
					break;
			}
		}
		if (mode != CONTEXT_BACK)
			ClearVars(calls + 1, true); // the locals of calls that are over (SAVE CONTEXT, or CHAIN, was in a SUB)
		if (load)
		{
			/* The calls and the loops go on. So does a FOR's variable, if it is there again; if not, its NEXT is an
			   error, and EXIT FOR leaves it */
			g_LocalIndex = level, g_forindex = fors, g_doindex = dos;
			CtxRead(CtxAt(&g_forindex), &p, 4);
			for (int i = 0; i < fors; i++)
			{
				struct s_forstack *f = &g_forstack[i], old;
				if (f->var != NULL)
				{
					if (var[i] == 0 || CtxVar(f->var) != var[i])
						f->var = NULL;
				}
				else if (i < p)
				{ // (it went with SAVE CONTEXT CLEAR)
					CtxRead(CtxAt(g_forstack_main) + i * sizeof(old), &old, sizeof(old));
					if (old.forptr == f->forptr && old.level == f->level && CtxVar(old.var))
						f->var = old.var;
				}
			}
			for (int i = 0; i < dos; i++)
				g_dostack[i].fast_state = DOFAST_UNTRIED; // (its variable is looked for again)
		}
		CtxCleared = false;
#ifndef PICOMITEMIN
		if (CtxFont != NULL)
		{ // LOAD FONT's font as it was; one loaded since has gone
#if defined(rp2350)
			if (CtxFont < MMHeap && CtxFont != font)
				FreeMemory(CtxFont); // it was in the PSRAM, whose contents are not saved, and another has gone there since
			else
#endif
				LoadedFontSet(CtxFont);
		}
#endif
	}
	if (CtxFile != NULL)
		lfs_file_close(&lfs, &file);
	CtxFile = NULL;
	free(cfg.buffer);
	if (by != NULL)
	{
		if (*by == 0)
			error(room ? "Close what was opened after SAVE CONTEXT first" : "Not enough memory");
		if (*by == ' ')
			error("There is no saved context");
		error("A variable is in use by $", by);
	}
#if defined(rp2350)
	if (!PSRAMsize)
#endif
		if (mode != CONTEXT_KEEP)
			lfs_remove(&lfs, "/.vars");
	if (CtxProgram == ProgramStamp)
	{
		SymBindInit();
		NameIndexRebuild();
		return;
	}
	/* The context is another program's (CHAIN), or was saved by another RUN: the tables of its TYPEs and of its IFs came
	   back with it, and this program needs its own */
	IfTableFree();
#ifdef STRUCTENABLED
	StructTableFree();
#endif
	if (load)
	{
		unsigned char *line = CurrentLinePtr; // (the program goes on in this line)
#ifdef rp2350
		int live = RBLive; // (the program itself is as it was)
		PrepareProgram(false);
		RBLive = live;
#else
		PrepareProgram(false);
#endif
		CurrentLinePtr = line;
	}
}
/* EDIT FILE has the heap for its buffer while the program's variables are aside, and ContextBack puts them back: at its end,
   or after an error in it. */
bool ContextOut = false;
static uint32_t CtxOpen; // the files that were open
void MIPS16 ContextTake(void)
{
	const char *by;
	CloseAudio(1);
	UserInterruptsOff();
#if defined(PICOMITEVGA) || defined(GUICONTROLS)
	CursorBufferFree(); // (it is made again when the cursor is next drawn: in the editor too, where the variables were)
#endif
	if ((by = AnyKept()) != NULL && *by != 'G') // (a GUI LISTBOX only reads its array, and not in the editor)
		error("A variable is in use by $", by);
	SaveContext();
	CtxOpen = 0;
	for (int i = 1; i <= MAXOPENFILES; i++)
		if (FileTable[i].com)
			CtxOpen |= 1 << i;
	ContextOut = true;
	ClearVars(0, false);
	/* ClearVars only releases user-variable allocations.  When a sizeable program is in ProgMemory (e.g. ~50KB)
	   PrepareProgram has also allocated the structure type definitions and, on OPTION PROFILING ON, the perf counter
	   arrays - top-down GetMemory pages that ClearVars does not touch.  On the RP2040 VGA build the heap is only 100KB
	   and EDIT_BUFFER_SIZE is ~96KB (bottom-up, contiguous), so any top-down occupancy is fatal.  (The IF table goes in
	   HeapReleaseForBuffer.) */
#ifdef STRUCTENABLED
	StructTableFree();
#endif
	ProfilingFree();
}
void MIPS16 ContextBack(void)
{
	int e = FSerror;
	if (!ContextOut)
		return;
	ContextOut = false;
	for (int i = 1; i <= MAXOPENFILES; i++)
		if (FileTable[i].com && !(CtxOpen & 1 << i))
			ForceFileClose(i); // (the editor's: an error came while it had one)
#if defined(PICOMITEVGA) || defined(GUICONTROLS)
	CursorBufferFree();
#endif
	RestoreContext(CONTEXT_BACK);
	FSerror = e;
}
extern void chdir(char *p);
void MIPS16 do_chain(unsigned char *cmdline)
{
#if defined(USBKEYBOARD) && defined(GUICONTROLS) && defined(PICOMITEVGA)
	/* In a program the keyboard stays as it was, displayed or hidden, as with
	   FLASH CHAIN and RAM CHAIN. At the prompt this starts a program: as do_run,
	   see the comment there. */
	if (CurrentLinePtr == NULL)
		OSK_OnRunStart();
#endif
	unsigned char *filename = (unsigned char *)"", *cmd_args = (unsigned char *)"";
	unsigned char *cmdbuf = GetMemory(STRINGSIZE);
	int cmdlen = strlen((char *)cmdline);
	if (cmdlen > STRINGSIZE - 1)
		cmdlen = STRINGSIZE - 1;
	memcpy(cmdbuf, cmdline, cmdlen); // the statement only, not 256 bytes whatever its length
	cmdbuf[cmdlen] = 0;
	getcsargs(&cmdbuf, 3);
	switch (argc)
	{
	case 0:
		break;
	case 1:
		filename = getCstring(argv[0]);
		break;
	case 2:
		cmd_args = getCstring(argv[1]);
		break;
	default:
		filename = getCstring(argv[0]);
		if (*argv[2])
			cmd_args = getCstring(argv[2]);
		break;
	}

	// The memory allocated by getCstring() is not preserved across
	// a call to FileLoadProgram() so we need to cache 'filename' and
	// 'cmd_args' on the stack.
	unsigned char buf[MAXSTRLEN + 1];
	if (snprintf((char *)buf, MAXSTRLEN + 1, "\"%s\",%s", filename, cmd_args) > MAXSTRLEN)
	{
		error("RUN command line too long");
	}
	FreeMemory(cmdbuf);
	unsigned char *pcmd_args = buf + strlen((char *)filename) + 3; // *** THW 16/4/23
	// (no *cmdline = 0: cmdline is the program itself, which a RAM slot runs in place - the zero
	// stayed and the next run CHAINed to no file, issue #109)
#ifdef PICOMITEVGA
	/* do_end's setmode puts the default font and colours back.  In a program they
	   stay as they are, as with FLASH CHAIN and RAM CHAIN: see below.  At the prompt
	   this starts a program, as RUN does. */
	bool inprogram = CurrentLinePtr != NULL;
	int font = gui_font, fcolour = gui_fcolour, bcolour = gui_bcolour;
#endif
	do_end(false);
	/* The program's threads end here, before the heap is emptied with their stacks and records in it: their program is
	   the one being replaced (CHAIN is the main program's only) */
	THREADS_END();
	SaveContext();
	ClearVars(0, false);
	InitHeap(false);
	if (*buf && !FileLoadProgram(buf, true, false))
		return;
	ClearRuntime(false);
	if (PrepareProgram(true))
	{
		// Error in program - print message and don't run
		RestoreContext(CONTEXT_CHAIN);
		PrintPreprogramError();
		return;
	}
	RestoreContext(CONTEXT_CHAIN);
	/* What PrepareProgram made above (the TYPE definitions, the IF jump table...)
	   went when the variables came back, as it was where they are.  So the
	   program is prepared again, in the memory they leave; this pass cannot fail,
	   the first having checked the program.
	   A kept variable of a structure type carries the type's number, so the
	   chained program must declare the TYPEs in the same order (the manual). */
	PrepareProgram(true);
#ifdef PICOMITEVGA
	/* Now the next program's fonts are in the table: a font that went with the
	   last program leaves the default selected, as FontsChanged does for the others */
	if (inprogram)
	{
		if (FontTable[font >> 4] != NULL)
			SetFont(font);
		gui_fcolour = fcolour;
		gui_bcolour = bcolour;
	}
#endif
	if (Option.DISPLAY_CONSOLE && (SPIREAD || Option.NoScroll))
	{
		ClearScreen(gui_bcolour);
		CurrentX = 0;
		CurrentY = 0;
	}
	// Create a global constant MM.CMDLINE$ containing 'cmd_args'.
	//    void *ptr = findvar((unsigned char *)"MM.CMDLINE$", V_NOFIND_ERR);
	CtoM(pcmd_args);
	//    memcpy(cmdlinebuff, pcmd_args, *pcmd_args + 1); // *** THW 16/4/23
	Mstrcpy(cmdlinebuff, pcmd_args);
	IgnorePIN = false;
	if (LibPresent())
		ExecuteProgram(LibMemory); // run anything that might be in the library
	if (*ProgMemory != T_NEWLINE)
		return; // no program to run
#ifdef PICOMITEWEB
	cleanserver();
#endif
#ifndef USBKEYBOARD
	if (mouse0 == false && Option.MOUSE_CLOCK)
		initMouse0(0); // see if there is a mouse to initialise
#endif
	ChainedProgram = true;
	nextstmt = ProgMemory;
}
void cmd_chain(void)
{
	THREAD_MAIN_ONLY(); // (the main program's only: Thread.c)
	do_chain(cmdline);
}

void cmd_select(void)
{
	int i, type;
	unsigned char *p, *rp = NULL, *SaveCurrentLinePtr;
	void *v;
	MMFLOAT f = 0;
	long long int i64 = 0;
	unsigned char s[STRINGSIZE];

	// these are the tokens that we will be searching for
	// they are cached the first time this command is called

	type = T_NOTYPE;
	v = DoExpression(cmdline, &type); // evaluate the select case value
	type = TypeMask(type);
	if (type & T_NBR)
		f = *(MMFLOAT *)v;
	if (type & T_INT)
		i64 = *(long long int *)v;
	if (type & T_STR)
	{
		Mstrcpy((unsigned char *)s, (unsigned char *)v);
		ClearSpecificTempMemory(v); // free temp memory now that value is copied
	}
	// now search through the program looking for a matching CASE statement
	// i tracks the nesting level of any nested SELECT CASE commands
	SaveCurrentLinePtr = CurrentLinePtr; // save where we are because we will have to fake CurrentLinePtr to get errors reported correctly
	i = 1;
	p = nextstmt;
	while (1)
	{
		p = GetNextCommand(p, &rp, (unsigned char *)"No matching END SELECT");
		CommandToken tkn = commandtbl_at(p);

		if (tkn == cmdSELECT_CASE)
			i++; // found a nested SELECT CASE command, increase the nested count and carry on searching
		// is this a CASE stmt at the same level as this SELECT CASE.
		if (tkn == cmdCASE && i == 1)
		{
			int t;
			MMFLOAT ft, ftt;
			long long int i64t, i64tt;
			unsigned char *st, *stt;

			CurrentLinePtr = rp; // and report errors at the line we are on
			p++;				 // step past rest of command token
			// loop through the comparison elements on the CASE line.  Each element is separated by a comma
			do
			{
				p++;
				skipspace(p);
				t = type;
				// check for CASE IS,  eg  CASE IS > 5  -or-  CASE > 5  and process it if it is
				// an operator can be >, <>, etc but it can also be a prefix + or - so we must not catch them
				unsigned char *isp;
				if ((isp = checkstring(p, (unsigned char *)"IS")) || ((tokentype(*p) & T_OPER) && !(*p == GetTokenValue((unsigned char *)"+") || *p == GetTokenValue((unsigned char *)"-"))))
				{
					int o;
					if (isp)
						p = isp;
					skipspace(p);
					if (tokentype(*p) & T_OPER)
						o = *p++ - C_BASETOKEN; // get the operator
					else
						SyntaxError();
					;
					if (type & T_NBR)
						ft = f;
					if (type & T_INT)
						i64t = i64;
					if (type & T_STR)
						st = s;
					while (o != E_END)
						p = doexpr(p, &ft, &i64t, &st, &o, &t); // get the right hand side of the expression and evaluate the operator in o
					if (!(t & T_INT))
						SyntaxError();
					; // comparisons must always return an integer
					if (i64t)
					{ // evaluates to true
						skipelement(p);
						nextstmt = p;
						CurrentLinePtr = SaveCurrentLinePtr;
						return; // if we have a match just return to the interpreter and let it execute the code
					}
					else
					{ // evaluates to false
						skipspace(p);
						continue;
					}
				}

				// it must be either a single value (eg, "foo") or a range (eg, "foo" TO "zoo")
				// evaluate the first value
				p = evaluate(p, &ft, &i64t, &st, &t, true);
				skipspace(p);
				if (*p == tokenTO)
				{ // is there is a TO keyword?
					p++;
					t = type;
					if (type & T_STR)
						st = StringKept(st, p, E_END);				// (a FUNCTION in it can change st's variable)
					p = evaluate(p, &ftt, &i64tt, &stt, &t, false); // evaluate the right hand side of the TO expression
					if (((type & T_NBR) && f >= ft && f <= ftt) || ((type & T_INT) && i64 >= i64t && i64 <= i64tt) || (((type & T_STR) && Mstrcmp(s, st) >= 0) && (Mstrcmp(s, stt) <= 0)))
					{
						if (type & T_STR)
						{
							ClearSpecificTempMemory(st);
							ClearSpecificTempMemory(stt);
						}
						skipelement(p);
						nextstmt = p;
						CurrentLinePtr = SaveCurrentLinePtr;
						return; // if we have a match just return to the interpreter and let it execute the code
					}
					else
					{
						skipspace(p);
						if (type & T_STR)
						{
							ClearSpecificTempMemory(st);
							ClearSpecificTempMemory(stt);
						}
						continue; // otherwise continue searching
					}
				}

				// if we got to here the element must be just a single match.  So make the test
				if (((type & T_NBR) && f == ft) || ((type & T_INT) && i64 == i64t) || ((type & T_STR) && Mstrcmp(s, st) == 0))
				{
					if (type & T_STR)
						ClearSpecificTempMemory(st);
					skipelement(p);
					nextstmt = p;
					CurrentLinePtr = SaveCurrentLinePtr;
					return; // if we have a match just return to the interpreter and let it execute the code
				}
				if (type & T_STR)
					ClearSpecificTempMemory(st);
				skipspace(p);
			} while (*p == ','); // keep looping through the elements on the CASE line
			checkend(p);
			CurrentLinePtr = SaveCurrentLinePtr;
		}

		// test if we have found a CASE ELSE statement at the same level as this SELECT CASE
		// if true it means that we did not find a matching CASE - so execute this code
		if (tkn == cmdCASE_ELSE && i == 1)
		{
			p += sizeof(CommandToken); // step over the token
			checkend(p);
			skipelement(p);
			nextstmt = p;
			CurrentLinePtr = SaveCurrentLinePtr;
			return;
		}

		if (tkn == cmdEND_SELECT)
		{
			i--;
			p++;
		} // found an END SELECT so decrement our nested counter

		if (i == 0)
		{
			// found our matching END SELECT stmt.  Step over it and continue with the statement after it
			skipelement(p);
			nextstmt = p;
			CurrentLinePtr = SaveCurrentLinePtr;
			return;
		}
	}
}

// if we have hit a CASE or CASE ELSE we must search for a END SELECT at this level and resume at that point
void cmd_case(void)
{
	int i;
	unsigned char *p;
	// search through the program looking for a END SELECT statement
	// i tracks the nesting level of any nested SELECT CASE commands
	i = 1;
	p = nextstmt;
	while (1)
	{
		p = GetNextCommand(p, NULL, (unsigned char *)"No matching END SELECT");
		CommandToken tkn = commandtbl_at(p);
		if (tkn == cmdSELECT_CASE)
			i++; // found a nested SELECT CASE command, we now need to search for its END CASE
		if (tkn == cmdEND_SELECT)
			i--; // found an END SELECT so decrement our nested counter
		if (i == 0)
		{
			// found our matching END SELECT stmt.  Step over it and continue with the statement after it
			skipelement(p);
			nextstmt = p;
			break;
		}
	}
}

void MIPS16 cmd_input(void)
{
	unsigned char s[STRINGSIZE];
	unsigned char *p, *sp, *tp;
	int i, fnbr;
	getargs(&cmdline, (MAX_ARG_COUNT * 2) - 1, (unsigned char *)",;"); // this is a macro and must be the first executable stmt

	// is the first argument a file number specifier?  If so, get it
	if (argc >= 3 && *argv[0] == '#')
	{
		argv[0]++;
		fnbr = getinteger(argv[0]);
		i = 2;
	}
	else
	{
		fnbr = 0;
		// is the first argument a prompt?
		// if so, print it followed by an optional question mark
		if (argc >= 3 && *argv[0] == '"' && (*argv[1] == ',' || *argv[1] == ';'))
		{
			MMPrintString((char *)getCstring(argv[0]));
			if (*argv[1] == ';')
				MMPrintString((char *)"? ");
			i = 2;
		}
		else
		{
			MMPrintString((char *)"? "); // no prompt?  then just print the question mark
			i = 0;
		}
	}

	if (argc - i < 1)
		SyntaxError();
	;								 // no variable to input to
	// a line of its own, not inpbuf: another thread's EVAL or EXECUTE writes that while this one waits (Thread.c), and so
	// does the PRINT of a number in a FUNCTION called for a variable's index
	p = GetTempStrMemory();
	MMgetline(fnbr, (char *)p);

	// step through the variables listed for the input statement
	// and find the next item on the line and assign it to the variable
	for (; i < argc; i++)
	{
		sp = s; // sp is a temp pointer into s[]
		if (*argv[i] == ',' || *argv[i] == ';')
			continue;
		skipspace(p);
		if (*p != 0)
		{
			if (*p == '"')
			{		 // if it is a quoted string
				p++; // step over the quote
				while (*p && *p != '"')
					*sp++ = *p++; // and copy everything upto the next quote
				while (*p && *p != ',')
					p++; // then find the next comma
			}
			else
			{ // otherwise it is a normal string of characters
				while (*p && *p != ',')
					*sp++ = *p++; // copy up to the comma
				while (sp > s && sp[-1] == ' ')
					sp--; // and trim trailing whitespace
			}
		}
		*sp = 0;					   // terminate the string
		tp = findvar(argv[i], V_FIND); // get the variable and save its new value
		if (VREC(g_VarIndex)->type & T_CONST)
			StandardError(22);
		int inp_vtype = VREC(g_VarIndex)->type;
		int inp_size = VREC(g_VarIndex)->size;
#ifdef STRUCTENABLED
		if (g_StructMemberType != 0)
		{
			inp_vtype = g_StructMemberType;
			if (g_StructMemberType & T_STR)
				inp_size = g_StructMemberSize;
		}
#endif
		if (inp_vtype & T_STR)
		{
			if (strlen((char *)s) > inp_size)
				error("String too long");
			strcpy((char *)tp, (char *)s);
			CtoM(tp); // convert to a MMBasic string
		}
		else if (inp_vtype & T_INT)
		{
			*((long long int *)tp) = strtoll((char *)s, (char **)&sp, 10); // convert to an integer
		}
		else
			*((MMFLOAT *)tp) = (MMFLOAT)atof((char *)s);
		if (*p == ',')
			p++;
	}
}

void MIPS16 cmd_trace(void)
{
	if (checkstring(cmdline, (unsigned char *)"ON"))
		TraceOn = true;
	else if (checkstring(cmdline, (unsigned char *)"OFF"))
		TraceOn = false;
	else if (checkstring(cmdline, (unsigned char *)"LIST"))
	{
		int i;
		cmdline += 4;
		skipspace(cmdline);
		if (*cmdline == 0 || *cmdline == (unsigned char)'\'') //'
			i = TRACE_BUFF_SIZE - 1;
		else
			i = getint(cmdline, 0, TRACE_BUFF_SIZE - 1);
		i = TraceBuffIndex - i;
		if (i < 0)
			i += TRACE_BUFF_SIZE;
		while (i != TraceBuffIndex)
		{
			if (TraceBuff[i] >= ProgMemory && TraceBuff[i] <= ProgMemory + MAX_PROG_SIZE)
			{
				inpbuf[0] = '[';
				IntToStr((char *)inpbuf + 1, CountLines(TraceBuff[i]), 10);
				strcat((char *)inpbuf, "]");
			}
			else if (TraceBuff[i])
			{
				strcpy((char *)inpbuf, "[Lib]");
			}
			else
			{
				inpbuf[0] = 0;
			}
			MMPrintString((char *)inpbuf);
			if (++i >= TRACE_BUFF_SIZE)
				i = 0;
		}
	}
	else
		StandardError(36);
}
/*
 *----------------------------------------------------------------------
 *
 * mystrncasecmp --
 *
 *  Compares two strings, ignoring case differences.
 *
 * Results:
 *  Compares up to length chars of s1 and s2, returning -1, 0, or 1 if s1
 *  is lexicographically less than, equal to, or greater than s2 over
 *  those characters.
 *
 * Side effects:
 *  None.
 *
 *----------------------------------------------------------------------
 */
static inline int mystrncasecmp(
	const unsigned char *s1, /* First string. */
	const unsigned char *s2, /* Second string. */
	size_t length)			 /* Maximum number of characters to compare
							  * (stop earlier if the end of either string
							  * is reached). */
{
	register unsigned char u1, u2;

	for (; length != 0; length--, s1++, s2++)
	{
		u1 = (unsigned char)*s1;
		u2 = (unsigned char)*s2;
		if (mytoupper(u1) != mytoupper(u2))
		{
			return mytoupper(u1) - mytoupper(u2);
		}
		if (u1 == '\0')
		{
			return 0;
		}
	}
	return 0;
}

// Does the argument list of a NEXT (at xstart) name the FOR variable vname
// (vlen bytes)?  The name must be a whole word - bounded by non-namechars on
// both sides, otherwise "row" would falsely match the tail of "nrow" (and
// "col" of "ncol"), pairing the outer FOR with an inner NEXT.  Names may be
// symbols (see Symbols.h): a plain variable is compared as a name, anything
// more (an array element) as text with the symbols spelt out.
static int NextNamesVar(unsigned char *xstart, unsigned char *vname, int vlen)
{
	const unsigned char *s;
	int l;
	unsigned char *e = NameView(vname, &s, &l), *xp;
	if (*e == '$' || *e == '%' || *e == '!')
		e++;
	if (l && *e == 0)
		return SymFindName(xstart, vname);
	if (SymAny(vname, vlen))
	{
		unsigned char *v = GetTempMemory(STRINGSIZE);
		vlen = SymExpand(v, vname, vlen, STRINGSIZE - 1);
		if (vlen < 0)
			return 0;
		vname = v;
	}
	for (xp = xstart; *xp; xp++)
		;
	if (SymAny(xstart, xp - xstart))
	{
		unsigned char *x = GetTempMemory(STRINGSIZE);
		if (SymExpand(x, xstart, xp - xstart, STRINGSIZE - 1) < 0)
			return 0;
		xstart = x;
	}
	for (xp = xstart; *xp; xp++)
		if (mystrncasecmp(xp, vname, vlen) == 0 && (xp == xstart || !isnamechar(xp[-1])) && !isnamechar(xp[vlen]))
			return 1;
	return 0;
}

// The NEXT that closes the FOR loop on the variable vname, searching from p
// (the FOR's nextstmt).  With errmsg NULL it returns NULL where cmd_for
// raises its error, so the compiler can ask too (core/Stream.c).
// the first token tok (THEN, ELSE) from p outside quotes, or the zero that ends the element
static unsigned char *IfFindToken(unsigned char *p, int tok)
{
	int q = 0;
	for (; *p; p++)
	{
		if (*p == '"')
			q = !q;
		else if (!q && *p == (unsigned char)tok)
			break;
	}
	return p;
}

/* The command right after the next THEN or ELSE of a single-line IF, searching its element from q (the IF token, or a
   command this returned), or NULL at the element's end.  The tokeniser does not end an element at THEN or ELSE, so
   GetNextCommand never stops at a command there: ForFindNext and DoFindLoop ask this for the FOR, DO or WHILE in
   IF c THEN FOR ...: ...: NEXT, whose NEXT (or LOOP) they do see (issue 147). */
static unsigned char *IfInlineCommand(unsigned char *q)
{
	unsigned char *t, *e;
	if (commandtbl_at(q) != CMD_NOTOKEN)
		q += sizeof(CommandToken); // a command token's bytes can have THEN's value
	t = IfFindToken(q, tokenTHEN);
	e = IfFindToken(q, tokenELSE);
	if (e < t)
		t = e; // each stops at the element's end
	if (*t == 0)
		return NULL;
	t++;
	skipspace(t);
	return t;
}

unsigned char *ForFindNext(unsigned char *p, unsigned char *vname, int vlen, unsigned char *errmsg)
{
	int t = 1;
	unsigned char *tp;
	while (1)
	{
		p = GetNextCommand(p, &tp, errmsg);
		if (*p == 0)
			return NULL; // the end of the program (only when errmsg is NULL)
		CommandToken tkn = commandtbl_at(p);

		if (tkn == cmdFOR)
			t++; // count the FOR
		/* and a FOR right after a single-line IF's THEN or ELSE.  Not a NEXT there (IF c THEN NEXT i): that is a second
		   way to the end of a loop whose own NEXT follows as a statement, and counting it would pair the wrong NEXT. */
		if (tkn == cmdIF)
			for (unsigned char *q = IfInlineCommand(p); q; q = IfInlineCommand(q))
				if (commandtbl_at(q) == cmdFOR)
					t++;

		if (tkn == cmdNEXT)
		{ // is it NEXT
			unsigned char *xstart = p + sizeof(CommandToken);
			if (NextNamesVar(xstart, vname, vlen))
				t = 0; // found the matching NEXT
			else
				t--; // no luck, just decrement our stack counter
		}
		if (t == 0)
			return p; // found the matching NEXT
	}
}

// where the loop and the NEXT of a FOR's entry are while its values are worked out: nowhere. If they end in an error that
// ON ERROR SKIP steps over, the entry is left so (it kept the last loop's that had its place, whose NEXT then ran it too)
static const unsigned char ForNowhere[4];
unsigned char *const ForHalf = (unsigned char *)ForNowhere;

// the FOR of the variable at var, whose loop starts at forptr, is run: its entry on the stack, before its values. What the
// stack has of that variable or of this FOR goes first, as the program can have jumped out of the loop without its NEXT,
// which would find that too, and it would fill the stack: the variable can be another by now (it was erased: ForsEnd,
// MMBasic.c; or FOR a(k)). So does one whose values failed, and, if the stack is full, any whose variable was erased
void __attribute__((noinline)) ForPush(void *var, int vartype, const unsigned char *forptr)
{
	struct s_forstack *f;
	int i, k;
	for (i = k = 0; i < g_forindex; i++)
	{
		f = &g_forstack[i];
		if (f->level == g_LocalIndex && (f->var == var || f->forptr == forptr || f->forptr == ForHalf || (f->var == NULL && g_forindex == ForLimit)))
			continue;
		if (i != k)
			g_forstack[k] = *f;
		k++;
	}
	g_forindex = k;
	if (g_forindex == ForLimit)
		error("Too many nested FOR loops");
	f = &g_forstack[g_forindex++]; // (counted now in case functions use for loops)
	f->var = var;
	f->vartype = vartype;	 // the type of the variable
	f->level = g_LocalIndex; // and its level in terms of sub/funs
	f->forptr = f->nextptr = ForHalf;
}

// does the NEXT whose token is at p name more than one loop
static int NextOfMany(const unsigned char *p)
{
	int depth = 0;
	for (p += sizeof(CommandToken); *p; p++)
	{
		if (*p == ',' && depth == 0)
			return 1;
		if (*p == ')')
			depth--;
		if (*p == '(' || (tokentype(*p) & T_FUN))
			depth++;
	}
	return 0;
}

// the FOR whose entry is next above the stack's top has its values and its NEXT: a loop whose variable was erased, and
// that has the same NEXT, is over, if that NEXT closes one loop only (FOR i ... ERASE i: DIM i: FOR i ... NEXT i, or the
// NEXT would find it when this one has ended)
void __attribute__((noinline)) ForSettle(void)
{
	int i;
	for (i = 0; i < g_forindex; i++)
		if (g_forstack[i].var == NULL && g_forstack[i].level == g_LocalIndex && g_forstack[i].nextptr == g_forstack[g_forindex].nextptr && !NextOfMany(g_forstack[i].nextptr))
		{
			memmove(&g_forstack[i], &g_forstack[i + 1], (g_forindex - i) * sizeof(g_forstack[0]));
			g_forindex--;
			i--;
		}
}

// FOR command
#if LOWRAM
void cmd_for(void)
{
#else
void __not_in_flash_func(cmd_for)(void)
{
#endif

	int vlen, test;
	unsigned char ss[4]; // this will be used to split up the argument line
	unsigned char *p;
	void *vptr;
	unsigned char *vname, vtype;
	//	static unsigned char fortoken, nexttoken;

	// cache these tokens for speed
	//	if(!fortoken) fortoken = GetCommandValue((unsigned char *)"For");
	//	if(!nexttoken) nexttoken = GetCommandValue((unsigned char *)"Next");

	ss[0] = tokenEQUAL;
	ss[1] = tokenTO;
	ss[2] = tokenSTEP;
	ss[3] = 0;
	{							  // start a new block
		getargs(&cmdline, 7, ss); // getargs macro must be the first executable stmt in a block
		if (argc < 5 || argc == 6 || *argv[1] != ss[0] || *argv[3] != ss[1])
			error("FOR with misplaced = or TO");
		if (argc == 6 || (argc == 7 && *argv[5] != ss[2]))
			SyntaxError();
		;

		// get the variable name and trim any spaces
		vname = argv[0];
		if (*vname && *vname == ' ')
			vname++;
		while (*vname && vname[strlen((char *)vname) - 1] == ' ')
			vname[strlen((char *)vname) - 1] = 0;
		vlen = strlen((char *)vname);
		for (test = 0; test < g_forindex; test++) // (left without its NEXT, and now its variable can be the error: ForPush)
			if (g_forstack[test].forptr == nextstmt + 1 && g_forstack[test].level == g_LocalIndex)
				g_forstack[test].forptr = g_forstack[test].nextptr = ForHalf;
		vptr = findvar(argv[0], V_FIND); // create the variable
		if (VREC(g_VarIndex)->type & T_CONST)
			StandardError(22);
		vtype = TypeMask(VREC(g_VarIndex)->type);
#ifdef STRUCTENABLED
		if (g_StructMemberType != 0)
			vtype = TypeMask(g_StructMemberType);
#endif
		if (vtype & T_STR)
			StandardError(6); // sanity check

		ForPush(vptr, vtype, nextstmt + 1); // save the variable, its type and its level
		if (vtype & T_NBR)
		{
			*(MMFLOAT *)vptr = getnumber(argv[2]);					   // get the starting value for a float and save
			g_forstack[g_forindex - 1].tovalue.f = getnumber(argv[4]); // get the to value and save
			if (argc == 7)
				g_forstack[g_forindex - 1].stepvalue.f = getnumber(argv[6]); // get the step value for a float and save
			else
				g_forstack[g_forindex - 1].stepvalue.f = 1.0; // default is +1
		}
		else
		{
			*(long long int *)vptr = getinteger(argv[2]);				// get the starting value for an integer and save
			g_forstack[g_forindex - 1].tovalue.i = getinteger(argv[4]); // get the to value and save
			if (argc == 7)
				g_forstack[g_forindex - 1].stepvalue.i = getinteger(argv[6]); // get the step value for an integer and save
			else
				g_forstack[g_forindex - 1].stepvalue.i = 1; // default is +1
		}
		g_forindex--;

		g_forstack[g_forindex].forptr = nextstmt + 1; // return to here when looping

		// now find the matching NEXT command
		p = ForFindNext(nextstmt, vname, vlen, (unsigned char *)"No matching NEXT");
		g_forstack[g_forindex].nextptr = p; // pointer to the start of the NEXT command
		ForSettle();

		// test the loop value at the start
		if (g_forstack[g_forindex].vartype & T_INT)
			test = (g_forstack[g_forindex].stepvalue.i >= 0 && *(long long int *)vptr > g_forstack[g_forindex].tovalue.i) || (g_forstack[g_forindex].stepvalue.i < 0 && *(long long int *)vptr < g_forstack[g_forindex].tovalue.i);
		else
			test = (g_forstack[g_forindex].stepvalue.f >= 0 && *(MMFLOAT *)vptr > g_forstack[g_forindex].tovalue.f) || (g_forstack[g_forindex].stepvalue.f < 0 && *(MMFLOAT *)vptr < g_forstack[g_forindex].tovalue.f);

		if (test)
		{
			// loop is invalid at the start, so go to the end of the NEXT command
			skipelement(p); // find the command after the NEXT command
			nextstmt = p;	// this is where we will continue
		}
		else
		{
			g_forindex++; // save the loop data and continue on with the command after the FOR statement
		}
	}
}

#if LOWRAM
void cmd_next(void) // (tried in RAM 2026-10-02: la_24_2 1.8% slower, 6% with cmd_if also in RAM)
{
#else
#ifdef rp2350
void __not_in_flash_func(cmd_next)(void)
#else
void MIPS16 __not_in_flash_func(cmd_next)(void)
#endif
{
#endif
	int i, test;
	unsigned char *p;

	// Find the matching forstack entry by program position.  cmd_for stored
	// nextptr pointing to the NEXT statement whose argument list contains the
	// loop variable name, so this pointer comparison is valid for both named
	// (NEXT i) and unnamed (NEXT) forms.  makeargs never writes back to *p,
	// so cmdline still points into program memory at the first byte after the
	// NEXT token — the same location as nextptr + sizeof(CommandToken).
	// Search innermost-first so multi-variable NEXT (NEXT i, j) closes the
	// right loop.
	for (i = g_forindex - 1; i >= 0; i--)
	{
		p = g_forstack[i].nextptr + sizeof(CommandToken);
		skipspace(p);
		if (p == cmdline)
			goto breakout;
	}
	error("Cannot find a matching FOR");

breakout:
	if (g_forstack[i].var == NULL)
		error("Cannot find a matching FOR"); // (its variable was erased: ForsEnd, MMBasic.c)
	// apply the STEP value to the variable and test against the TO value
	if (g_forstack[i].vartype & T_INT)
	{
		*(long long int *)g_forstack[i].var += g_forstack[i].stepvalue.i;
		test = (g_forstack[i].stepvalue.i >= 0 && *(long long int *)g_forstack[i].var > g_forstack[i].tovalue.i) || (g_forstack[i].stepvalue.i < 0 && *(long long int *)g_forstack[i].var < g_forstack[i].tovalue.i);
	}
	else
	{
		*(MMFLOAT *)g_forstack[i].var += g_forstack[i].stepvalue.f;
		test = (g_forstack[i].stepvalue.f >= 0 && *(MMFLOAT *)g_forstack[i].var > g_forstack[i].tovalue.f) || (g_forstack[i].stepvalue.f < 0 && *(MMFLOAT *)g_forstack[i].var < g_forstack[i].tovalue.f);
	}

	if (test)
	{
		// the loop has terminated — remove it from the stack
		while (i < g_forindex - 1)
		{
			g_forstack[i] = g_forstack[i + 1];
			i++;
		}
		g_forindex--;
		// For multi-variable NEXT (e.g. NEXT j, i): if another loop also has
		// its nextptr pointing here, close it too.  g_forstack[i].var already
		// holds the direct variable pointer so no findvar needed.  Only a loop
		// of this SUB/FUNCTION level: in a recursive one every level's loop has
		// this same NEXT, and stepping the caller's loop here ran its body in
		// the callee and lost a loop (later "Cannot find a matching FOR").
		for (i = g_forindex - 1; i >= 0; i--)
		{
			p = g_forstack[i].nextptr + sizeof(CommandToken);
			skipspace(p);
			if (p == cmdline && g_forstack[i].level == g_LocalIndex)
				goto breakout;
		}
	}
	else
	{
		// we have not reached the terminal value yet, so go back and loop again
		nextstmt = g_forstack[i].forptr;
	}
}

/* ---------------------------------------------------------------------------
   DO fast path. A WHILE/UNTIL condition of the form "var OP number" or
   "number OP var" - var a numeric scalar, OP one of < > <= >= = <> - is
   resolved once to a pointer at the variable's value, so each LOOP compares
   directly instead of running the expression evaluator. The compare repeats
   the evaluator's own (compare() in Operators.c): as integers only when both
   sides are integers, otherwise in float, by the sign of the difference. The
   number is read by the evaluator itself, so its value and type are exactly
   what the normal path gets. A DO WHILE condition is compiled when the DO
   starts and a LOOP WHILE one at its first LOOP, where the evaluator would
   first read it, so an error is reported where it always was. The pointer
   stays valid while the DO entry exists: a local cannot go before its frame
   (which also drops the entry), and erase() calls DoFastForget for a global.
   --------------------------------------------------------------------------- */
#define DOFAST_LT 1
#define DOFAST_GT 2
#define DOFAST_LTE 3
#define DOFAST_GTE 4
#define DOFAST_EQ 5
#define DOFAST_NE 6
#define DOFAST_VARINT 1	  // the variable is an integer
#define DOFAST_INTCMP 2	  // both sides are integers: compare as integers
#define DOFAST_LITFIRST 4 // "number OP var": the difference is number - var

// a scalar name the fast path can take: no struct member, string, array or call
static unsigned char *DoFastSkipName(unsigned char *p)
{
	if (issymbol(*p))
	{
		const unsigned char *s;
		int l;
		p = NameView(p, &s, &l);
		if (memchr(s, '.', l))
			return NULL;
	}
	else
	{
		if (!isnamestart(*p))
			return NULL;
		while (isnamechar(*p))
		{
			if (*p == '.')
				return NULL;
			p++;
		}
	}
	if (*p == '$')
		return NULL;
	if (*p == '%' || *p == '!')
		p++;
	unsigned char *q = p;
	skipspace(q);
	if (*q == '(')
		return NULL;
	return p;
}

// a numeric literal: the characters getvalue() takes as a number
static unsigned char *DoFastSkipNumber(unsigned char *p)
{
	if (*p == '&')
	{
		int c = mytoupper(p[1]);
		if (c != 'H' && c != 'O' && c != 'B')
			return NULL;
		p += 2;
		if (!isxdigit(*p))
			return NULL;
		while (isxdigit(*p))
			p++;
		return p;
	}
	if (!((*p >= '0' && *p <= '9') || *p == '.'))
		return NULL;
	while ((*p >= '0' && *p <= '9') || *p == '.' || *p == '+' || *p == '-' || *p == 'E' || *p == 'e')
		p++;
	return p;
}

static int DoFastOp(unsigned char c)
{
	if (c < C_BASETOKEN || !(tokentype(c) & T_OPER))
		return 0;
	void (*fp)(void) = tokenfunction(c);
	if (fp == op_lt)
		return DOFAST_LT;
	if (fp == op_gt)
		return DOFAST_GT;
	if (fp == op_lte)
		return DOFAST_LTE;
	if (fp == op_gte)
		return DOFAST_GTE;
	if (fp == op_equal)
		return DOFAST_EQ;
	if (fp == op_ne)
		return DOFAST_NE;
	return 0;
}

// compile the condition at p for the DO entry ds; leaves fast_state ON or OFF
static void DoFastCompile(unsigned char *p, struct s_dostack *ds, int until)
{
	unsigned char *name, *lit, *litend, *q;
	int op, flags = 0;
	ds->fast_state = DOFAST_OFF;
	skipspace(p);
	if (isnamestartsym(*p))
	{ // var OP number
		name = p;
		if ((q = DoFastSkipName(p)) == NULL)
			return;
		skipspace(q);
		if ((op = DoFastOp(*q)) == 0)
			return;
		q++;
		skipspace(q);
		lit = q;
		if ((litend = DoFastSkipNumber(q)) == NULL)
			return;
		q = litend;
	}
	else
	{ // number OP var
		lit = p;
		if ((litend = DoFastSkipNumber(p)) == NULL)
			return;
		q = litend;
		skipspace(q);
		if ((op = DoFastOp(*q)) == 0)
			return;
		q++;
		skipspace(q);
		name = q;
		if ((q = DoFastSkipName(q)) == NULL)
			return;
		flags |= DOFAST_LITFIRST;
	}
	skipspace(q);
	if (!(*q == 0 || *q == '\''))
		return; // more to the condition than that
	unsigned char buf[40];
	int n = litend - lit;
	if (n >= (int)sizeof(buf))
		return;
	memcpy(buf, lit, n);
	buf[n] = 0;
	MMFLOAT f;
	long long int i64;
	unsigned char *s;
	int t = T_NOTYPE;
	evaluate(buf, &f, &i64, &s, &t, false); // the number, read exactly as the evaluator reads it
	void *var = findvar(name, V_NOFIND_NULL);
	if (var == NULL)
		return; // not created yet: the normal path will do that
	int vt = VREC(g_VarIndex)->type;
#ifdef STRUCTENABLED
	if (g_StructMemberType || (vt & T_STRUCT))
		return;
#endif
	if ((vt & (T_STR | T_CONST)) || !(vt & (T_INT | T_NBR)) || DimIsAllocated(RAW_DIM((*VREC(g_VarIndex)), 0)))
		return;
	if (vt & T_INT)
		flags |= DOFAST_VARINT;
	if ((vt & T_INT) && (t & T_INT))
	{
		flags |= DOFAST_INTCMP;
		ds->fast_limit.i = i64;
	}
	else
		ds->fast_limit.f = (t & T_INT) ? (MMFLOAT)i64 : f;
	ds->fast_var = var;
	ds->fast_varindex = g_VarIndex;
	ds->fast_op = op;
	ds->fast_until = until;
	ds->fast_flags = flags;
	ds->fast_state = DOFAST_ON;
}

// the condition's value (before any UNTIL), computed as the evaluator would
static inline int __attribute__((always_inline)) DoFastTest(struct s_dostack *ds)
{
	long long int r;
	if (ds->fast_flags & DOFAST_INTCMP)
	{
		long long int v = *(long long int *)ds->fast_var, l = ds->fast_limit.i;
		if (ds->fast_op == DOFAST_EQ)
			return v == l;
		if (ds->fast_op == DOFAST_NE)
			return v != l;
		r = (ds->fast_flags & DOFAST_LITFIRST) ? (l > v) - (l < v) : (v > l) - (v < l); // (a difference overflows far apart)
	}
	else
	{
		MMFLOAT v = (ds->fast_flags & DOFAST_VARINT) ? (MMFLOAT) * (long long int *)ds->fast_var : *(MMFLOAT *)ds->fast_var;
		MMFLOAT d = (ds->fast_flags & DOFAST_LITFIRST) ? ds->fast_limit.f - v : v - ds->fast_limit.f;
		r = (d > 0) ? 1 : (d < 0) ? -1 : 0;
	}
	switch (ds->fast_op)
	{
	case DOFAST_LT:
		return r < 0;
	case DOFAST_GT:
		return r > 0;
	case DOFAST_LTE:
		return r <= 0;
	case DOFAST_GTE:
		return r >= 0;
	case DOFAST_EQ:
		return r == 0;
	default:
		return r != 0;
	}
}

// ERASE/REDIM freed the global in this slot: DO conditions using it evaluate normally
void DoFastForget(int slot)
{
	for (int i = 0; i < g_doindex; i++)
		if (g_dostack[i].fast_state == DOFAST_ON && g_dostack[i].fast_varindex == slot)
			g_dostack[i].fast_state = DOFAST_OFF;
}

#if LOWRAM
void cmd_do(void)
{
#else
void MIPS16 __not_in_flash_func(cmd_do)(void)
{
#endif
	int i, doUntil;
	unsigned char *p, *evalp;
	if (cmdtoken == cmdWHILE)
		StandardError(36);
	// if it is a DO loop find the WHILE/UNTIL token and (if found) get a pointer to its expression
	while (*cmdline && *cmdline != tokenWHILE && *cmdline != tokenUNTIL)
		cmdline++;
	if (*cmdline == tokenWHILE || *cmdline == tokenUNTIL)
	{
		doUntil = (*cmdline == tokenUNTIL);
		evalp = ++cmdline;
	}
	else
	{
		doUntil = 0;
		evalp = NULL;
	}

	// check if this loop is already in the stack and remove it if it is
	// this is necessary as the program can jump out of the loop without hitting
	// the LOOP or WEND stmt and this will eventually result in a stack overflow
	for (i = 0; i < g_doindex; i++)
	{
		/* (at this SUB level only: a recursive call reaches the same DO while
		   its caller's loop is still running - issue 33) */
		if (g_dostack[i].doptr == nextstmt && g_dostack[i].level == g_LocalIndex)
		{
			while (i < g_doindex - 1)
			{
				g_dostack[i] = g_dostack[i + 1]; // copy all fields
				i++;
			}
			g_doindex--;
			break;
		}
	}

	// add our pointers to the top of the stack
	if (g_doindex == DoLimit)
		error("Too many nested DO or WHILE loops");
	g_dostack[g_doindex].evalptr = evalp;
	g_dostack[g_doindex].doptr = nextstmt;
	g_dostack[g_doindex].level = g_LocalIndex;
	g_dostack[g_doindex].untiltest = doUntil;

	// now find the matching LOOP command
	p = DoFindLoop(nextstmt, cmdtoken, (unsigned char *)"No matching LOOP");
	g_dostack[g_doindex].loopptr = p;

	// Scan the LOOP statement's arguments (needed for conflict check and fast-cond)
	unsigned char *loop_arg = p + sizeof(CommandToken);
	while (*loop_arg && *loop_arg < 0x80)
		loop_arg++;

	if (g_dostack[g_doindex].evalptr != NULL)
	{
		// if this is a DO WHILE ... LOOP statement
		// search the LOOP statement for a WHILE or UNTIL token (p is pointing to the matching LOOP statement)
		if (*loop_arg == tokenWHILE)
			error("LOOP has a WHILE test");
		if (*loop_arg == tokenUNTIL)
			error("LOOP has an UNTIL test");
	}

	// the DO fast path: a DO WHILE/UNTIL condition is compiled here, a LOOP
	// WHILE/UNTIL one at the first LOOP (where the evaluator first reads it)
	g_dostack[g_doindex].fast_state = DOFAST_UNTRIED;
	if (evalp != NULL)
		DoFastCompile(evalp, &g_dostack[g_doindex], doUntil);
	else if (*loop_arg != tokenWHILE && *loop_arg != tokenUNTIL)
		g_dostack[g_doindex].fast_state = DOFAST_OFF; // DO ... LOOP with no condition

	g_doindex++;

	// do the evaluation (if there is something to evaluate) and if false go straight to the command after the LOOP or WEND statement
	if (g_dostack[g_doindex - 1].evalptr != NULL)
	{
		int condval;
		condval = (getnumber(g_dostack[g_doindex - 1].evalptr) != 0);
		if (g_dostack[g_doindex - 1].untiltest)
			condval = !condval; // DO UNTIL: skip body if condition is already true
		if (!condval)
		{
			g_doindex--;							 // remove the entry in the table
			nextstmt = g_dostack[g_doindex].loopptr; // point to the LOOP or WEND statement
			skipelement(nextstmt);					 // skip to the next command
		}
	}
}

// The LOOP that closes the DO (command token dotoken) whose nextstmt is p.
// With errmsg NULL it returns NULL where cmd_do raises its error, so the
// compiler can ask too (core/Stream.c).
unsigned char *DoFindLoop(unsigned char *p, CommandToken dotoken, unsigned char *errmsg)
{
	int i = 1;
	unsigned char *tp;
	while (1)
	{
		p = GetNextCommand(p, &tp, errmsg);
		if (*p == 0)
			return NULL; // the end of the program (only when errmsg is NULL)
		CommandToken tkn = commandtbl_at(p);
		if (tkn == dotoken)
			i++; // entered a nested DO or WHILE loop
		if (tkn == cmdIF) // a DO (or WHILE) right after a single-line IF's THEN or ELSE (see IfInlineCommand)
			for (unsigned char *q = IfInlineCommand(p); q; q = IfInlineCommand(q))
				if (commandtbl_at(q) == dotoken)
					i++;
		if (tkn == cmdLOOP)
			i--; // exited a nested loop
		if (i == 0)
			return p; // found our matching LOOP or WEND stmt
	}
}

#if WEBRP2350
void cmd_loop(void)
{
#else
void MIPS16 __not_in_flash_func(cmd_loop)(void)
{
#endif
	unsigned char *p;
	int tst = 0; // initialise tst to stop the compiler from complaining
	int i;

	// search the do table looking for an entry with the same program position as this LOOP statement,
	// the most recent first: in a recursive SUB or FUNCTION that is the current call's (issue 33)
	for (i = g_doindex - 1; i >= 0; i--)
	{
		p = g_dostack[i].loopptr + sizeof(CommandToken);
		skipspace(p);
		if (p == cmdline)
		{
			// found a match
			struct s_dostack *ds = &g_dostack[i];
			if (ds->fast_state == DOFAST_UNTRIED)
			{ // a LOOP WHILE/UNTIL condition, read for the first time
				ds->fast_state = DOFAST_OFF;
				if (*cmdline == tokenWHILE || *cmdline == tokenUNTIL)
					DoFastCompile(cmdline + 1, ds, *cmdline == tokenUNTIL);
			}
			if (ds->fast_state == DOFAST_ON)
			{
				tst = DoFastTest(ds);
				if (ds->fast_until)
					tst = !tst;
				goto do_loop_branch;
			}
			// first check if the DO statement had a WHILE component
			// if not find the WHILE statement here and evaluate it
			if (g_dostack[i].evalptr == NULL)
			{ // if it was a DO without a WHILE/UNTIL
				if (*cmdline >= 0x80)
				{ // if there is something
					if (*cmdline != tokenWHILE && *cmdline != tokenUNTIL)
						SyntaxError();
					int isUntil = (*cmdline == tokenUNTIL);
					unsigned char *condkey = ++cmdline; // advance past the keyword token
					int condval;
					condval = (getnumber(condkey) != 0);
					tst = isUntil ? !condval : condval;
				}
				else
				{
					tst = 1;		   // and loop forever
					checkend(cmdline); // make sure that there is nothing else
				}
			}
			else
			{ // if was DO WHILE or DO UNTIL
				int condval;
				condval = (getnumber(g_dostack[i].evalptr) != 0);
				tst = g_dostack[i].untiltest ? !condval : condval; // UNTIL inverts: loop while condition is false
				checkend(cmdline);								   // make sure that there is nothing else
			}
		do_loop_branch:
			// test the expression value and reset the program pointer if we are still looping
			// otherwise remove this entry from the do stack
			if (tst)
				nextstmt = g_dostack[i].doptr; // loop again
			else
			{
				// the loop has terminated
				// remove the entry in the table, then just let the default nextstmt run and continue on from there
				g_doindex = i;
				// just let the default nextstmt run
			}
			return;
		}
	}
	error("LOOP without a matching DO");
}

void cmd_exitfor(void)
{
	nextstmt = ForTop()->nextptr;
	g_forindex--;
	checkend(cmdline);
	skipelement(nextstmt);
}

void cmd_exit(void)
{
	NeedDo();
	nextstmt = g_dostack[--g_doindex].loopptr;
	checkend(cmdline);
	skipelement(nextstmt);
}

void cmd_error(void)
{
	unsigned char *s;
	if (*cmdline && *cmdline != '\'')
	{
		s = getCstring(cmdline);
		// CurrentLinePtr = NULL;                                      // suppress printing the line that caused the issue
		error("$", (char *)s); // the text as the argument: as the format its %, @, $, | ... read arguments there are none of (issue #110)
	}
	else
		error("");
}

#ifndef rp2350
void cmd_randomize(void)
{
	int i;
	getcsargs(&cmdline, 1);
	if (argc == 1)
		i = getinteger(argv[0]);
	else
		i = time_us_32() & 0x7FFFFFFF; // the counter passes 2^31 after 35.8 minutes: keep the seed positive
	if (i < 0)
		StandardError(21);
	srand(i);
}
#endif

// this is the Sub or Fun command
// it simply skips over text until it finds the end of it
void cmd_subfun(void)
{
	unsigned char *p;
	unsigned short returntoken, errtoken;

	if (gosubindex != 0)
		error("No matching END declaration"); // we have hit a SUB/FUN while in another SUB or FUN
	if (cmdtoken == cmdSUB)
	{
		returntoken = cmdENDSUB;
		errtoken = cmdENDFUNCTION;
	}
	else
	{
		returntoken = cmdENDFUNCTION;
		errtoken = cmdENDSUB;
	}
	p = nextstmt;
	while (1)
	{
		p = GetNextCommand(p, NULL, (unsigned char *)"No matching END declaration");
		CommandToken tkn = commandtbl_at(p);
		if (tkn == cmdSUB || tkn == cmdFUN || tkn == errtoken)
			error("No matching END declaration");
		if (tkn == returntoken)
		{ // found the next return
			skipelement(p);
			nextstmt = p; // point to the next command
			break;
		}
	}
}
// this is the Sub or Fun command
// it simply skips over text until it finds the end of it
void cmd_comment(void)
{
	unsigned char *p;
	unsigned short returntoken;

	returntoken = GetCommandValue((unsigned char *)"*/");
	//	errtoken = cmdENDSUB;
	p = nextstmt;
	while (1)
	{
		p = GetNextCommand(p, NULL, (unsigned char *)"No matching END declaration");
		CommandToken tkn = commandtbl_at(p);
		if (tkn == cmdComment)
			error("No matching END declaration");
		if (tkn == returntoken)
		{ // found the next return
			skipelement(p);
			nextstmt = p; // point to the next command
			break;
		}
	}
}
void cmd_endcomment(void)
{
}

void cmd_gosub(void)
{
	if (gosubindex >= GosubLimit)
		error("Too many nested GOSUB");
	char *return_to = (char *)nextstmt;
	if (isnamestartsym(*cmdline))
		nextstmt = findlabel(cmdline);
	else
		nextstmt = findline(getinteger(cmdline), true);
	IgnorePIN = false;

	errorstack[gosubindex] = CurrentLinePtr;
	substack[gosubindex] = NULL; // a GOSUB runs in the SUB it was called from
	gosubstack[gosubindex++] = (unsigned char *)return_to;
	g_LocalIndex++;
#ifdef SUBPROFILE
	EnterLocalFrame(); // open a new local-variable frame for this GOSUB
#endif
	CurrentLinePtr = nextstmt;
}

// MID$( = and BYTE( ='s string: the variable's own, found once (an index with a FUNCTION in it was worked out twice).
// Anything more than a variable, as a$ + b$, is a string of its own, and the change is lost, as it always was.
static unsigned char *MIPS16 StringToChange(unsigned char *arg)
{
	unsigned char *s = findvar(arg, V_NOFIND_ERR), *end;
	if (VREC(g_VarIndex)->type & T_CONST)
		StandardError(22);
	if (!(FoundType() & T_STR))
		error("Not a string");
	end = skipvar(arg, true);
	skipspace(end);
	return *end ? getstring(arg) : s;
}

void cmd_mid(void)
{
	unsigned char *p;
	getcsargs(&cmdline, 5);
	unsigned char *sourcestring = StringToChange(argv[0]);
	int size = FoundSize();
	int start = getint(argv[2], 1, sourcestring[0]);
	int num = -1;
	if (argc == 5)
		num = getint(argv[4], 0, sourcestring[0]);
	if (start + (num < 0 ? 0 : num - 1) > sourcestring[0])
		error("Selection exceeds length of string");
	cmdline = GetAssignedValue(cmdline); // the '=' after the closing bracket (issue #101)
	unsigned char *value = getstring(cmdline);
	if (start + (num < 0 ? 0 : num - 1) > sourcestring[0])
		error("Selection exceeds length of string"); // (a FUNCTION in the value can have made the string shorter)
	int len = value[0];
	if (value == sourcestring)
	{ // MID$(a$, 2) = a$: a copy, as the text moves
		value = GetTempStrMemory();
		Mstrcpy(value, sourcestring);
	}
	if (num == -1)
	{ // no length: as many characters as the value has, up to the end of the string (what was past it went into the
	  // variable after it: issue #183)
		if (len > sourcestring[0] - start + 1)
			len = sourcestring[0] - start + 1;
		num = len;
	}
	p = (unsigned char *)&value[1];
	if (num == len)
		memcpy(&sourcestring[start], p, num);
	else
	{
		int change = len - num;
		if (sourcestring[0] + change > size)
			error("String too long");
		memmove(&sourcestring[start + len], &sourcestring[start + num], sourcestring[0] - (start + num - 1));
		sourcestring[0] += change;
		memcpy(&sourcestring[start], p, len);
	}
}
void cmd_byte(void)
{
	getcsargs(&cmdline, 3);
	unsigned char *sourcestring = StringToChange(argv[0]);
	int start = getint(argv[2], 1, sourcestring[0]);
	cmdline = GetAssignedValue(cmdline); // the '=' after the closing bracket (issue #101)
	int value = getint(cmdline, 0, 255);
	sourcestring[start] = value;
}
void cmd_bit(void)
{
	int bit_vtype;
	getcsargs(&cmdline, 3);
	uint64_t *source = (uint64_t *)findvar(argv[0], V_NOFIND_ERR);
	if (VREC(g_VarIndex)->type & T_CONST)
		StandardError(22);
	bit_vtype = VREC(g_VarIndex)->type;
#ifdef STRUCTENABLED
	if (g_StructMemberType != 0)
		bit_vtype = g_StructMemberType;
#endif
	if (!(bit_vtype & T_INT))
		error("Not an integer");
	uint64_t bit = (uint64_t)1 << (uint64_t)getint(argv[2], 0, 63);
	cmdline = GetAssignedValue(cmdline); // the '=' after the closing bracket (issue #101)
	int value = getint(cmdline, 0, 1);
	if (value)
		*source |= bit;
	else
		*source &= (~bit);
}
void cmd_flags(void)
{
	while (*cmdline && tokenfunction(*cmdline) != op_equal)
		cmdline++;
	if (!*cmdline)
		SyntaxError();
	;
	g_flag = getinteger(++cmdline);
}

void cmd_flag(void)
{
	getcsargs(&cmdline, 1);
	uint64_t bit = (uint64_t)1 << (uint64_t)getint(argv[0], 0, 63);
	cmdline = GetAssignedValue(cmdline); // the '=' after the closing bracket (issue #101)
	int value = getint(cmdline, 0, 1);
	if (value)
		g_flag |= bit;
	else
		g_flag &= ~bit;
}

void MIPS16 __not_in_flash_func(cmd_return)(void)
{
	checkend(cmdline);
	if (gosubindex == 0 || gosubstack[gosubindex - 1] == NULL)
		error("Nothing to return to");
	ClearVars(g_LocalIndex--, true); // delete any local variables
#ifdef SUBPROFILE
	LeaveLocalFrame(); // pop this GOSUB's local frame
#endif
	g_TempMemoryIsChanged = true;		 // signal that temporary memory should be checked
	nextstmt = gosubstack[--gosubindex]; // return to the caller
	CurrentLinePtr = errorstack[gosubindex];
}
#ifdef rp2350
// === Frame command implementation ===
// Generalised frame/panel system with grid-based box drawing,
// automatic panel registration, and panel-aware text output.

#define c_topleft 218
#define c_topright 191
#define c_bottomleft 192
#define c_bottomright 217
#define c_horizontal 196
#define c_vertical 179
#define c_cross 197
#define c_tup 193
#define c_tdown 194
#define c_tleft 195
#define c_tright 180
#define c_d_topleft 201
#define c_d_topright 187
#define c_d_bottomleft 200
#define c_d_bottomright 188
#define c_d_horizontal 205
#define c_d_vertical 186
#define c_d_cross 206
#define c_d_tup 202
#define c_d_tdown 203
#define c_d_tleft 204
#define c_d_tright 185
#define c_ds_tleft 198	// single vertical, double horizontal right
#define c_ds_tright 181 // single vertical, double horizontal left
#define c_sd_tleft 199	// double vertical, single horizontal right
#define c_sd_tright 182 // double vertical, single horizontal left

typedef struct
{
	int x1, y1; // top-left of panel interior (panel-local coords)
	int x2, y2; // bottom-right of panel interior
	int cx, cy; // cursor within panel (relative to x1/y1)
	bool active;
	uint16_t *buffer;	// buffer to write to (NULL = main frame)
	int buf_stride;		// row stride of buffer (0 = use framex)
	uint8_t default_fc; // default foreground colour (RGB121 index)
	uint8_t default_bc; // default background colour (RGB121 index)
	uint16_t *vbuf;		// virtual buffer (NULL = no vbuf, write direct)
	int vw, vh;			// virtual buffer dimensions
	int sx, sy;			// scroll/viewport offset into virtual buffer
} FramePanel;

typedef struct
{
	uint16_t *buffer;  // overlay's own frame buffer
	int width, height; // dimensions in characters
	int panel_id;	   // which panel ID this overlay is
	int ox, oy;		   // display position on main frame
	bool visible;	   // shown or hidden
	int zorder;		   // z-order (higher = on top)
} FrameOverlay;

unsigned short *frame = NULL, *outframe = NULL;
static bool framecursor_on = false; // FRAME CURSOR ON/OFF â€” serial cursor visibility
static int frame_last_panel = 0;	// last panel_id written to by FRAME PRINT
static int framex = 0, framey = 0;
static int lcd_cursor_x = -1, lcd_cursor_y = -1; // LCD cursor screen position
static bool lcd_cursor_active = false;			 // LCD inverted cursor is drawn
static uint64_t lcd_cursor_blink_time = 0;		 // last blink toggle (microseconds)
static bool lcd_cursor_blink_on = false;		 // true = cursor visible (inverted), false = normal
#define CURSOR_BLINK_US 500000					 // cursor blink interval (500ms)
static FramePanel *framepanels = NULL;
static int num_panels = 0;
static int max_panels = 0;
static FrameOverlay *frame_overlays = NULL;
static int num_overlays = 0;
static int max_overlays = 0;
static int overlay_zcounter = 0;

// Ensure the framepanels array can hold at least 'needed' panels.
// Grows the allocation in chunks of 8 when required.
static void ensure_panels(int needed)
{
	if (needed <= max_panels)
		return;
	int newmax = (needed + 7) & ~7; // round up to next multiple of 8
	FramePanel *np = (FramePanel *)GetMemory(newmax * sizeof(FramePanel));
	if (framepanels)
	{
		memcpy(np, framepanels, num_panels * sizeof(FramePanel));
		FreeMemorySafe((void **)&framepanels);
	}
	memset(&np[num_panels], 0, (newmax - num_panels) * sizeof(FramePanel));
	framepanels = np;
	max_panels = newmax;
}

static void MIPS16 free_overlays(void)
{
	for (int i = 0; i < num_overlays; i++)
	{
		FreeMemorySafe((void **)&frame_overlays[i].buffer);
	}
	FreeMemorySafe((void **)&frame_overlays);
	num_overlays = 0;
	max_overlays = 0;
	overlay_zcounter = 0;
}

static FrameOverlay MIPS16 *find_overlay_by_panel(int panel_id)
{
	for (int i = 0; i < num_overlays; i++)
	{
		if (frame_overlays[i].panel_id == panel_id)
			return &frame_overlays[i];
	}
	return NULL;
}

void MIPS16 closeframe(void)
{
	free_overlays();
	// Free any vbufs
	for (int i = 0; i < num_panels; i++)
	{
		if (framepanels[i].vbuf)
			FreeMemorySafe((void **)&framepanels[i].vbuf);
	}
	if (frame)
	{
		FreeMemorySafe((void **)&frame);
		FreeMemorySafe((void **)&outframe);
	}
	FreeMemorySafe((void **)&framepanels);
	num_panels = 0;
	max_panels = 0;
	framex = 0;
	framey = 0;
	framecursor_on = false;
	frame_last_panel = 0;
	lcd_cursor_active = false;
	lcd_cursor_x = -1;
	lcd_cursor_y = -1;
	lcd_cursor_blink_time = 0;
	lcd_cursor_blink_on = false;
}

static inline void framewritechar_to(uint16_t *buf, int stride, int x, int y, uint8_t ascii, uint8_t fcolour, uint8_t bcolour)
{
	buf[(y * stride) + x] = ascii | (fcolour << 8) | (bcolour << 12);
}

static inline void framewritechar(int x, int y, uint8_t ascii, uint8_t fcolour, uint8_t bcolour)
{
	if (x < 0 || x >= framex || y < 0 || y >= framey)
		return;
	frame[(y * framex) + x] = ascii | (fcolour << 8) | (bcolour << 12);
}

static inline uint16_t framegetchar(int x, int y)
{
	return frame[(y * framex) + x];
}

// Draw a single cell to LCD ONLY at screen position (x,y) with given cell value.
// Does NOT touch serial output at all.
static void MIPS16 frame_draw_cell_at(int x, int y, uint16_t cell)
{
	int ch = cell & 0xFF;
	if (ch == 0)
		ch = ' ';
	// Save and restore gui colours so we don't corrupt serial state
	int save_fc = gui_fcolour, save_bc = gui_bcolour;
	gui_fcolour = colours[(cell >> 8) & 0xF];
	gui_bcolour = colours[(cell >> 12) & 0xF];
	CurrentX = x * gui_font_width;
	CurrentY = y * gui_font_height;
	DisplayPutC(ch);
	gui_fcolour = save_fc;
	gui_bcolour = save_bc;
}

// Restore the cell under the LCD cursor to its normal (non-inverted) state.
static void MIPS16 frame_restore_lcd_cursor(void)
{
	if (!lcd_cursor_active || !outframe)
		return;
	if (lcd_cursor_x < 0 || lcd_cursor_x >= framex ||
		lcd_cursor_y < 0 || lcd_cursor_y >= framey)
	{
		lcd_cursor_active = false;
		return;
	}
	uint16_t cell = outframe[lcd_cursor_y * framex + lcd_cursor_x];
	frame_draw_cell_at(lcd_cursor_x, lcd_cursor_y, cell);
	lcd_cursor_active = false;
}

// Draw the LCD cursor by inverting fg/bg at the given screen position.
static void MIPS16 frame_draw_lcd_cursor(int x, int y)
{
	if (!outframe || x < 0 || x >= framex || y < 0 || y >= framey)
		return;
	uint16_t cell = outframe[y * framex + x];
	// Swap fg (bits 8-11) and bg (bits 12-15)
	int fg = (cell >> 8) & 0xF;
	int bg = (cell >> 12) & 0xF;
	// If fg == bg, inversion would be invisible; force a visible contrast
	if (fg == bg)
	{
		fg = (bg == 0xF) ? 0 : 0xF; // white on black, or black on white
	}
	int ch = cell & 0xFF;
	if (ch == 0)
		ch = ' ';
	uint16_t inverted = ch | (bg << 8) | (fg << 12);
	frame_draw_cell_at(x, y, inverted);
	lcd_cursor_x = x;
	lcd_cursor_y = y;
	lcd_cursor_active = true;
}

// Toggle cursor blink at screen position (x,y) using time_us_64().
// Handles both LCD (invert/restore) and serial (show/hide) cursors.
// Call repeatedly from wait loops; it returns immediately if not time to toggle yet.
static void MIPS16 frame_blink_cursor(int screen_x, int screen_y)
{
	if (!framecursor_on)
		return;
	uint64_t now = time_us_64();
	if (now - lcd_cursor_blink_time < CURSOR_BLINK_US)
		return;
	lcd_cursor_blink_time = now;
	lcd_cursor_blink_on = !lcd_cursor_blink_on;
	if (lcd_cursor_blink_on)
	{
		// Show cursor
		if (Option.DISPLAY_TYPE)
			frame_draw_lcd_cursor(screen_x, screen_y);
		SSPrintString("\033[?25h");
	}
	else
	{
		// Hide cursor
		if (Option.DISPLAY_TYPE && lcd_cursor_active)
			frame_restore_lcd_cursor();
		SSPrintString("\033[?25l");
	}
}

// Get buffer and stride for a panel (overlay or main frame)
static inline void MIPS16 panel_buf(FramePanel *pnl, uint16_t **buf, int *stride)
{
	if (pnl->vbuf)
	{
		// Virtual buffer: all writes go here
		*buf = pnl->vbuf;
		*stride = pnl->vw;
	}
	else if (pnl->buffer)
	{
		*buf = pnl->buffer;
		*stride = pnl->buf_stride;
	}
	else
	{
		*buf = frame;
		*stride = framex;
	}
}

// Get the write origin and dimensions for a panel.
// For vbuf panels, writes target the full virtual buffer at (0,0).
// For normal panels, writes target the panel interior in the frame/overlay buffer.
static inline void panel_write_geometry(FramePanel *pnl, int *ox, int *oy, int *pw, int *ph)
{
	if (pnl->vbuf)
	{
		*ox = 0;
		*oy = 0;
		*pw = pnl->vw;
		*ph = pnl->vh;
	}
	else
	{
		*ox = pnl->x1;
		*oy = pnl->y1;
		*pw = pnl->x2 - pnl->x1 + 1;
		*ph = pnl->y2 - pnl->y1 + 1;
	}
}

// Get the border/frame buffer (overlay buffer or main frame), bypassing vbuf.
// Used for operations that modify the border/decoration area (TITLE, HLINE).
static inline void MIPS16 panel_border_buf(FramePanel *pnl, uint16_t **buf, int *stride)
{
	if (pnl->buffer)
	{
		*buf = pnl->buffer;
		*stride = pnl->buf_stride;
	}
	else
	{
		*buf = frame;
		*stride = framex;
	}
}

// A character of a panel's border. A FRAME PANEL at the edge of the frame has no room for one there (its border row
// or column would be -1, or one past the frame): nothing is written (issue #188). An overlay always has its border.
static void MIPS16 panel_border_char(FramePanel *pnl, int x, int y, uint8_t ascii, uint8_t fcolour, uint8_t bcolour)
{
	if (pnl->buffer)
		framewritechar_to(pnl->buffer, pnl->buf_stride, x, y, ascii, fcolour, bcolour);
	else
		framewritechar(x, y, ascii, fcolour, bcolour);
}

// true if the border round a panel is a double one, by its top left corner
static bool MIPS16 panel_border_double(FramePanel *pnl)
{
	uint16_t *buf;
	int stride;
	if (pnl->x1 < 1 || pnl->y1 < 1)
		return false;
	panel_border_buf(pnl, &buf, &stride);
	return (buf[(pnl->y1 - 1) * stride + (pnl->x1 - 1)] & 0xFF) == c_d_topleft;
}

// Flush the visible viewport of a vbuf panel into the main frame or overlay buffer.
static void MIPS16 panel_flush_vbuf(FramePanel *pnl)
{
	if (!pnl->vbuf)
		return;
	int pw = pnl->x2 - pnl->x1 + 1; // visible width
	int ph = pnl->y2 - pnl->y1 + 1; // visible height
	// Determine destination buffer (main frame or overlay)
	uint16_t *dst;
	int dstride;
	if (pnl->buffer)
	{
		dst = pnl->buffer;
		dstride = pnl->buf_stride;
	}
	else
	{
		dst = frame;
		dstride = framex;
	}
	for (int vy = 0; vy < ph; vy++)
	{
		int src_y = pnl->sy + vy;
		int dst_y = pnl->y1 + vy;
		for (int vx = 0; vx < pw; vx++)
		{
			int src_x = pnl->sx + vx;
			uint16_t cell;
			if (src_x >= 0 && src_x < pnl->vw && src_y >= 0 && src_y < pnl->vh)
				cell = pnl->vbuf[src_y * pnl->vw + src_x];
			else
				cell = ' ' | ((uint16_t)pnl->default_fc << 8) | ((uint16_t)pnl->default_bc << 12);
			dst[dst_y * dstride + (pnl->x1 + vx)] = cell;
		}
	}
}

// Lightweight cursor positioning â€” updates CurrentX/Y and sends VT100 position.
// Does NOT toggle the VGA or serial cursor visibility, so safe to use during rendering.
static void MIPS16 SMoveCursor(int x, int y)
{
	char s[30];
	CurrentX = x * gui_font_width;
	CurrentY = y * gui_font_height;
	sprintf(s, "\033[%d;%dH", y + 1, x + 1);
	SSPrintString(s);
}

// Map RGB121 4-bit colour index to ANSI foreground SGR code (30-37, 90-97).
// Background codes are foreground + 10 (40-47, 100-107).
static const uint8_t rgb121_to_ansi[16] = {
	30, // 0:  BLACK
	34, // 1:  BLUE
	32, // 2:  MYRTLE        -> green
	36, // 3:  COBALT        -> cyan
	32, // 4:  MIDGREEN      -> green
	94, // 5:  CERULEAN      -> bright blue
	92, // 6:  GREEN         -> bright green
	96, // 7:  CYAN          -> bright cyan
	31, // 8:  RED
	35, // 9:  MAGENTA
	33, // 10: RUST          -> yellow
	95, // 11: FUCHSIA       -> bright magenta
	93, // 12: BROWN         -> bright yellow
	95, // 13: LILAC         -> bright magenta
	93, // 14: YELLOW        -> bright yellow
	97	// 15: WHITE         -> bright white
};

static void MIPS16 SColour(int colour, int fore)
{
	char s[12];
	int code = rgb121_to_ansi[RGB121(colour) & 0xF];
	if (!fore)
		code += 10; // background offset: 40-47, 100-107
	if (fore)
		gui_fcolour = colour;
	else
		gui_bcolour = colour;
	sprintf(s, "\033[%dm", code);
	SSPrintString(s);
}

// Draw a box grid with cols x rows subdivisions and register each cell as a panel.
// x, y: top-left corner of outer box (char coords)
// w, h: outer box span â€” right border at x+w, bottom at y+h
// Interior per column = (w - cols) / cols chars (remainder spread across first columns)
// Interior per row    = (h - rows) / rows chars
static void MIPS16 draw_grid_box(int x, int y, int w, int h, int cols, int rows, int fc, bool dual)
{
	int *col_pos = (int *)GetMemory((cols + 2) * sizeof(int));
	int *row_pos = (int *)GetMemory((rows + 2) * sizeof(int));
	int base_cw = (w - cols) / cols;
	int col_rem = (w - cols) % cols;
	col_pos[0] = 0;
	for (int i = 0; i < cols; i++)
	{
		int cw = base_cw + (i < col_rem ? 1 : 0);
		col_pos[i + 1] = col_pos[i] + cw + 1;
	}
	int base_rh = (h - rows) / rows;
	int row_rem = (h - rows) % rows;
	row_pos[0] = 0;
	for (int i = 0; i < rows; i++)
	{
		int rh = base_rh + (i < row_rem ? 1 : 0);
		row_pos[i + 1] = row_pos[i] + rh + 1;
	}
	// Draw horizontal lines and junction characters
	for (int r = 0; r <= rows; r++)
	{
		int yy = y + row_pos[r];
		for (int c = 0; c <= cols; c++)
		{
			int xx = x + col_pos[c];
			int ch;
			if (r == 0 && c == 0)
				ch = dual ? c_d_topleft : c_topleft;
			else if (r == 0 && c == cols)
				ch = dual ? c_d_topright : c_topright;
			else if (r == rows && c == 0)
				ch = dual ? c_d_bottomleft : c_bottomleft;
			else if (r == rows && c == cols)
				ch = dual ? c_d_bottomright : c_bottomright;
			else if (r == 0)
				ch = dual ? c_d_tdown : c_tdown;
			else if (r == rows)
				ch = dual ? c_d_tup : c_tup;
			else if (c == 0)
				ch = dual ? c_d_tleft : c_tleft;
			else if (c == cols)
				ch = dual ? c_d_tright : c_tright;
			else
				ch = dual ? c_d_cross : c_cross;
			framewritechar(xx, yy, ch, fc, 0);
		}
		for (int c = 0; c < cols; c++)
		{
			for (int xx = x + col_pos[c] + 1; xx < x + col_pos[c + 1]; xx++)
			{
				framewritechar(xx, yy, dual ? c_d_horizontal : c_horizontal, fc, 0);
			}
		}
	}
	// Draw vertical lines between rows
	for (int r = 0; r < rows; r++)
	{
		for (int yy = y + row_pos[r] + 1; yy < y + row_pos[r + 1]; yy++)
		{
			for (int c = 0; c <= cols; c++)
			{
				framewritechar(x + col_pos[c], yy, dual ? c_d_vertical : c_vertical, fc, 0);
			}
		}
	}
	// Register panels (row-major order: left-to-right, top-to-bottom)
	ensure_panels(num_panels + cols * rows);
	for (int r = 0; r < rows; r++)
	{
		for (int c = 0; c < cols; c++)
		{
			framepanels[num_panels].x1 = x + col_pos[c] + 1;
			framepanels[num_panels].y1 = y + row_pos[r] + 1;
			framepanels[num_panels].x2 = x + col_pos[c + 1] - 1;
			framepanels[num_panels].y2 = y + row_pos[r + 1] - 1;
			framepanels[num_panels].cx = 0;
			framepanels[num_panels].cy = 0;
			framepanels[num_panels].active = true;
			framepanels[num_panels].default_fc = RGB121(gui_fcolour);
			framepanels[num_panels].default_bc = 0;
			num_panels++;
		}
	}
	FreeMemorySafe((void **)&col_pos);
	FreeMemorySafe((void **)&row_pos);
}

// Render frame buffer to screen with overlay compositing (differential update).
// Hides serial cursor only if cells change. Does NOT touch VGA cursor.
// Returns 1 if any cells were updated, 0 if not.
// Caller must ensure Option.DISPLAY_CONSOLE is set before calling if VGA output is needed.
static int MIPS16 frame_render(void)
{
	// Flush vbuf panels: copy the visible viewport into the main frame/overlay buffer
	for (int pi = 0; pi < num_panels; pi++)
	{
		if (framepanels[pi].active && framepanels[pi].vbuf)
			panel_flush_vbuf(&framepanels[pi]);
	}

	int savefcol = gui_fcolour;
	int lasty = -1, lastx = -1, lastc = -1, lastbc = -1;
	int changed = 0;
	for (int y = 0; y < framey; y++)
	{
		for (int x = 0; x < framex; x++)
		{
			// Start with main frame content
			uint16_t c = framegetchar(x, y);
			// Composite visible overlays (highest z-order wins)
			int best_z = -1;
			for (int oi = 0; oi < num_overlays; oi++)
			{
				FrameOverlay *ov = &frame_overlays[oi];
				if (!ov->visible)
					continue;
				if (x >= ov->ox && x < ov->ox + ov->width &&
					y >= ov->oy && y < ov->oy + ov->height)
				{
					if (ov->zorder > best_z)
					{
						best_z = ov->zorder;
						int lx = x - ov->ox, ly = y - ov->oy;
						c = ov->buffer[ly * ov->width + lx];
					}
				}
			}
			if (c != outframe[(y * framex) + x])
			{
				if (!changed)
				{
					// First change: hide serial cursor during render
					SSPrintString("\033[?25l");
					changed = 1;
				}
				outframe[(y * framex) + x] = c;
				if (y != lasty || x != lastx)
				{
					SMoveCursor(x, y);
					lastx = x + 1;
					lasty = y;
				}
				else
					lastx = x + 1;
				int outc = colours[(c >> 8) & 0xF];
				if (outc != lastc)
				{
					lastc = outc;
					SColour(outc, 1);
				}
				int outbc = colours[(c >> 12) & 0xF];
				if (outbc != lastbc)
				{
					lastbc = outbc;
					SColour(outbc, 0);
				}
				{
					int ch = c & 0xFF;
					if (ch == 0)
						ch = ' ';
					DisplayPutC(ch);
					SerialConsolePutC(ch, 0);
				}
			}
		}
	}
	if (changed)
	{
		gui_fcolour = savefcol;
		SColour(gui_fcolour, 1);
		SColour(gui_bcolour, 0);
	}
	return changed;
}

void MIPS16 cmd_frame(void)
{
	unsigned char *p = NULL;
	if ((p = checkstring(cmdline, (unsigned char *)"CREATE")))
	{
		if (frame)
			error("Frame already exists");
		if (Option.DISPLAY_TYPE)
		{
			framex = HRes / gui_font_width;
			framey = VRes / gui_font_height;
		}
		else
		{
			framex = Option.Width;
			framey = Option.Height;
		}
		frame = (uint16_t *)GetMemory(framex * framey * sizeof(uint16_t));
		outframe = (uint16_t *)GetMemory(framex * framey * sizeof(uint16_t));
		for (int i = 0; i < framex * framey; i++)
			outframe[i] = 0xFFFF;
		num_panels = 0;
		max_panels = 0;
		FreeMemorySafe((void **)&framepanels);
		Option.Width = framex;
		Option.Height = framey;
		char sp[20] = {0};
		strcpy(sp, "\033[8;");
		IntToStr(&sp[strlen(sp)], framey, 10);
		strcat(sp, ";");
		IntToStr(&sp[strlen(sp)], framex + 1, 10);
		strcat(sp, "t");
		SSPrintString(sp);
		SSPrintString("\0337\033[2J\033[H");
		ClearScreen(gui_bcolour);
		return;
	}
	if (!frame)
		error("Frame not created");
	if ((p = checkstring(cmdline, (unsigned char *)"CURSOR")))
	{
		// FRAME CURSOR ON | OFF | panel_id, x, y
		if (checkstring(p, (unsigned char *)"ON"))
		{
			framecursor_on = true;
		}
		else if (checkstring(p, (unsigned char *)"OFF"))
		{
			framecursor_on = false;
			SSPrintString("\033[?25l"); // hide serial cursor
			if (Option.DISPLAY_TYPE && lcd_cursor_active)
			{
				unsigned char sc = Option.DISPLAY_CONSOLE;
				Option.DISPLAY_CONSOLE = 1;
				frame_restore_lcd_cursor();
				SColour(gui_fcolour, 1);
				SColour(gui_bcolour, 0);
				Option.DISPLAY_CONSOLE = sc;
			}
		}
		else
		{
			// FRAME CURSOR panel_id, x, y â€” set the logical cursor position in a panel
			getcsvalues(&p, 5);
			volatile int nargs = argc;
			if (nargs < 5)
				SyntaxError();
			int panel_id = getint(argv[0], 1, num_panels);
			if (!framepanels[panel_id - 1].active)
				error("Panel not active");
			FramePanel *pnl = &framepanels[panel_id - 1];
			int pw = pnl->vbuf ? pnl->vw : (pnl->x2 - pnl->x1 + 1);
			int ph = pnl->vbuf ? pnl->vh : (pnl->y2 - pnl->y1 + 1);
			int cx = getint(argv[2], 0, pw - 1);
			int cy = getint(argv[4], 0, ph - 1);
			pnl->cx = cx;
			pnl->cy = cy;
		}
	}
	else if ((p = checkstring(cmdline, (unsigned char *)"BOX")))
	{
		// FRAME BOX x, y, w, h [, cols, rows [, fc [, DOUBLE]]]
		// Draws a grid box with cols x rows panels and registers each panel.
		// cols and rows default to 1 (simple box).
		// Panel IDs are assigned sequentially starting from the next available ID.
		int fc = gui_fcolour;
		int cols = 1, rows = 1;
		bool dual = false;
		getcsvaluesbut(&p, 17, ARG_WORD(7));
		if (argc < 7)
			SyntaxError();
		int x = getint(argv[0], 0, framex - 1);
		int y = getint(argv[2], 0, framey - 1);
		int w = getint(argv[4], 2, framex - 1 - x);
		int h = getint(argv[6], 2, framey - 1 - y);
		if (argc >= 9 && *argv[8])
			cols = getint(argv[8], 1, framex);
		if (argc >= 11 && *argv[10])
			rows = getint(argv[10], 1, framey);
		if (argc >= 13 && *argv[12])
			fc = getint(argv[12], 0, WHITE);
		if (argc >= 15 && *argv[14])
		{
			if (checkstring(argv[14], (unsigned char *)"DOUBLE"))
				dual = true;
		}
		if (w < 2 * cols)
			error("Box too narrow");
		if (h < 2 * rows)
			error("Box too short");

		fc = RGB121(fc);
		draw_grid_box(x, y, w, h, cols, rows, fc, dual);
	}
	else if ((p = checkstring(cmdline, (unsigned char *)"TITLE")))
	{
		// FRAME TITLE panel_id, text$ [, colour]
		// Centres text in the top border of the panel or overlay.
		getcsvalues(&p, 5);
		if (argc < 3)
			SyntaxError();
		int panel_id = getint(argv[0], 1, num_panels);
		if (!framepanels[panel_id - 1].active)
			error("Panel not active");
		FramePanel *pnl = &framepanels[panel_id - 1];
		unsigned char *text = getCstring(argv[2]);
		int tfc;
		if (argc >= 5 && *argv[4])
			tfc = RGB121(getint(argv[4], 0, WHITE));
		else
			tfc = pnl->default_fc;
		int tbc = pnl->default_bc;
		int tlen = strlen((char *)text);
		int pw = pnl->x2 - pnl->x1 + 1;
		if (tlen > pw - 2)
			tlen = pw - 2;
		int start = (pw - tlen) / 2;
		int border_y = pnl->y1 - 1;
		// Detect border style from top-left corner
		bool is_double = panel_border_double(pnl);
		// Write bracket-text-bracket into the border row
		int bx = pnl->x1 + start - 1;
		if (bx >= pnl->x1)
			panel_border_char(pnl, bx, border_y,
							  is_double ? c_ds_tright : c_tright, tfc, tbc);
		for (int i = 0; i < tlen; i++)
			panel_border_char(pnl, pnl->x1 + start + i, border_y,
							  text[i], tfc, tbc);
		bx = pnl->x1 + start + tlen;
		if (bx <= pnl->x2)
			panel_border_char(pnl, bx, border_y,
							  is_double ? c_ds_tleft : c_tleft, tfc, tbc);
	}
	else if ((p = checkstring(cmdline, (unsigned char *)"HLINE")))
	{
		// FRAME HLINE panel_id, row [, colour [, DOUBLE]]
		// Draws a horizontal divider across the panel at the given row,
		// with T-junction characters connecting to the left and right borders.
		int hfc = gui_fcolour;
		bool hdual = false;
		getcsvaluesbut(&p, 7, ARG_WORD(3));
		if (argc < 3)
			SyntaxError();
		int panel_id = getint(argv[0], 1, num_panels);
		if (!framepanels[panel_id - 1].active)
			error("Panel not active");
		FramePanel *pnl = &framepanels[panel_id - 1];
		int ph = pnl->y2 - pnl->y1 + 1;
		int row = getint(argv[2], 0, ph - 1);
		if (argc >= 5 && *argv[4])
			hfc = getint(argv[4], 0, WHITE);
		if (argc >= 7 && *argv[6])
		{
			if (checkstring(argv[6], (unsigned char *)"DOUBLE"))
				hdual = true;
		}
		hfc = RGB121(hfc);
		int hy = pnl->y1 + row;
		int hbc = pnl->default_bc;
		// Detect border style from top-left corner
		bool border_double = panel_border_double(pnl);
		// Left junction
		int lch, rch;
		if (border_double && hdual)
		{
			lch = c_d_tleft;
			rch = c_d_tright;
		}
		else if (border_double && !hdual)
		{
			lch = c_sd_tleft;
			rch = c_sd_tright;
		}
		else if (!border_double && hdual)
		{
			lch = c_ds_tleft;
			rch = c_ds_tright;
		}
		else
		{
			lch = c_tleft;
			rch = c_tright;
		}
		panel_border_char(pnl, pnl->x1 - 1, hy, lch, hfc, hbc);
		panel_border_char(pnl, pnl->x2 + 1, hy, rch, hfc, hbc);
		for (int hx = pnl->x1; hx <= pnl->x2; hx++)
			panel_border_char(pnl, hx, hy, hdual ? c_d_horizontal : c_horizontal, hfc, hbc);
	}
	else if ((p = checkstring(cmdline, (unsigned char *)"PRINT")))
	{
		// FRAME PRINT panel_id, text$ [, fc [, WRAP]]
		// Writes text into the specified panel, advancing the panel's cursor.
		// Without WRAP: text that exceeds the panel width is clipped (discarded).
		// With WRAP:    text wraps to the next line within the panel.
		// Newline characters (\n) move to the start of the next line within the panel.
		bool wrap = false;
		getcsvaluesbut(&p, 7, ARG_WORD(3));
		if (argc < 3)
			SyntaxError();
		int panel_id = getint(argv[0], 1, num_panels);
		if (!framepanels[panel_id - 1].active)
			error("Panel not active");
		frame_last_panel = panel_id; // track for FRAME CURSOR ON
		FramePanel *pnl = &framepanels[panel_id - 1];
		p = getCstring(argv[2]);
		int fc;
		if (argc >= 5 && *argv[4])
			fc = RGB121(getint(argv[4], 0, WHITE));
		else
			fc = pnl->default_fc;
		int bc = pnl->default_bc;
		if (argc >= 7 && *argv[6])
		{
			if (checkstring(argv[6], (unsigned char *)"WRAP"))
				wrap = true;
		}
		uint16_t *pbuf;
		int pstride;
		panel_buf(pnl, &pbuf, &pstride);
		int ox, oy, pw, ph;
		panel_write_geometry(pnl, &ox, &oy, &pw, &ph);
		uint16_t bgfill = ' ' | ((uint16_t)fc << 8) | ((uint16_t)bc << 12);
		while (*p)
		{
			if (pnl->cy >= ph)
			{
				if (wrap)
				{
					// Auto-scroll: shift panel contents up one line
					for (int sy = 1; sy < ph; sy++)
					{
						memcpy((uint8_t *)&pbuf[(oy + sy - 1) * pstride + ox],
							   (uint8_t *)&pbuf[(oy + sy) * pstride + ox],
							   pw * sizeof(uint16_t));
					}
					// Clear the bottom line with background colour
					for (int fx = 0; fx < pw; fx++)
						pbuf[(oy + ph - 1) * pstride + ox + fx] = bgfill;
					pnl->cy = ph - 1;
					pnl->cx = 0;
				}
				else
					break;
			}
			if (*p == '\n')
			{
				pnl->cx = 0;
				pnl->cy++;
				p++;
				continue;
			}
			if (*p == '\r')
			{
				pnl->cx = 0;
				p++;
				continue;
			}
			if (pnl->cx >= pw)
			{
				if (wrap)
				{
					pnl->cx = 0;
					pnl->cy++;
					if (pnl->cy >= ph)
					{
						// Auto-scroll: shift panel contents up one line
						for (int sy = 1; sy < ph; sy++)
						{
							memcpy((uint8_t *)&pbuf[(oy + sy - 1) * pstride + ox],
								   (uint8_t *)&pbuf[(oy + sy) * pstride + ox],
								   pw * sizeof(uint16_t));
						}
						for (int fx = 0; fx < pw; fx++)
							pbuf[(oy + ph - 1) * pstride + ox + fx] = bgfill;
						pnl->cy = ph - 1;
					}
				}
				else
				{
					p++;
					continue;
				}
			}
			framewritechar_to(pbuf, pstride, ox + pnl->cx, oy + pnl->cy, *p, fc, bc);
			pnl->cx++;
			p++;
		}
	}
	else if ((p = checkstring(cmdline, (unsigned char *)"INPUT")))
	{
		// FRAME INPUT panel_id, variable [, prompt$ [, fc]]
		// Panel-aware line input. Displays optional prompt in the panel,
		// reads characters from the console echoing them into the panel buffer.
		// Handles backspace and wrapping. Enter terminates input.
		// Result is stored in the specified variable (string, integer, or float).
		// Works with both main-frame panels and visible overlays.
		getcsvaluesbut(&p, 7, ARG_LEAVE(1));
		if (argc < 3)
			SyntaxError();
		int panel_id = getint(argv[0], 1, num_panels);
		if (!framepanels[panel_id - 1].active)
			error("Panel not active");
		FramePanel *pnl = &framepanels[panel_id - 1];

		int fc = pnl->default_fc;
		int bc = pnl->default_bc;

		// Evaluate optional prompt before findvar
		unsigned char *prompt = NULL;
		if (argc >= 5 && *argv[4])
			prompt = getCstring(argv[4]);
		if (argc >= 7 && *argv[6])
			fc = RGB121(getint(argv[6], 0, WHITE));

		// Find the target variable
		unsigned char *vp = findvar(argv[2], V_FIND);
		if (VREC(g_VarIndex)->type & T_CONST)
			error("Cannot change a constant");
		int var_type = VREC(g_VarIndex)->type;
		int var_size = VREC(g_VarIndex)->size;
#ifdef STRUCTENABLED
		if (g_StructMemberType != 0)
		{
			var_type = g_StructMemberType;
			if (g_StructMemberType & T_STR)
				var_size = g_StructMemberSize;
		}
#endif

		// Get panel buffer info
		uint16_t *pbuf;
		int pstride;
		panel_buf(pnl, &pbuf, &pstride);
		int ox, oy, pw, ph;
		panel_write_geometry(pnl, &ox, &oy, &pw, &ph);
		uint16_t bgfill = ' ' | ((uint16_t)fc << 8) | ((uint16_t)bc << 12);

		// Write prompt into panel if given
		if (prompt)
		{
			while (*prompt)
			{
				if (*prompt == '\n')
				{
					pnl->cx = 0;
					pnl->cy++;
					prompt++;
					continue;
				}
				if (*prompt == '\r')
				{
					pnl->cx = 0;
					prompt++;
					continue;
				}
				if (pnl->cx >= pw)
				{
					pnl->cx = 0;
					pnl->cy++;
				}
				if (pnl->cy >= ph)
				{
					// Auto-scroll for prompt
					for (int sy = 1; sy < ph; sy++)
						memcpy(&pbuf[(oy + sy - 1) * pstride + ox],
							   &pbuf[(oy + sy) * pstride + ox],
							   pw * sizeof(uint16_t));
					for (int fx = 0; fx < pw; fx++)
						pbuf[(oy + ph - 1) * pstride + ox + fx] = bgfill;
					pnl->cy = ph - 1;
					pnl->cx = 0;
				}
				framewritechar_to(pbuf, pstride, ox + pnl->cx, oy + pnl->cy, *prompt, fc, bc);
				pnl->cx++;
				prompt++;
			}
		}

		// Determine overlay (if any) for cursor positioning
		FrameOverlay *input_ov = find_overlay_by_panel(panel_id);

		// Input loop
		unsigned char ibuf[STRINGSIZE];
		int nchars = 0;

		unsigned char save_console = Option.DISPLAY_CONSOLE;
		if (Option.DISPLAY_TYPE)
			Option.DISPLAY_CONSOLE = 1;

		while (1)
		{
			// Restore old LCD cursor before render so outframe comparison is clean
			if (lcd_cursor_active && Option.DISPLAY_TYPE)
				frame_restore_lcd_cursor();

			// Render frame to screen
			int changed = frame_render();

			// Position cursor at current input position in the panel
			int screen_x = pnl->x1 + pnl->cx - (pnl->vbuf ? pnl->sx : 0);
			int screen_y = pnl->y1 + pnl->cy - (pnl->vbuf ? pnl->sy : 0);
			if (input_ov && input_ov->visible)
			{
				screen_x += input_ov->ox;
				screen_y += input_ov->oy;
			}
			SMoveCursor(screen_x, screen_y);
			if (changed)
				SSPrintString("\033[?25h");

			// Draw LCD inverted cursor at input position and start blink cycle
			if (framecursor_on)
			{
				if (Option.DISPLAY_TYPE)
					frame_draw_lcd_cursor(screen_x, screen_y);
				lcd_cursor_blink_on = true;
				lcd_cursor_blink_time = time_us_64();
			}

			// Wait for a key, animating cursor blink
			int c;
			do
			{
				CheckAbort();
				frame_blink_cursor(screen_x, screen_y);
				c = MMInkey();
			} while (c == -1);

			// Restore cursor to normal before processing key
			if (lcd_cursor_active && Option.DISPLAY_TYPE)
				frame_restore_lcd_cursor();
			if (framecursor_on)
				SSPrintString("\033[?25l");

			if (c == '\r' || c == '\n')
				break;

			if (c == '\b' || c == 127)
			{
				// Backspace
				if (nchars > 0)
				{
					nchars--;
					// Move cursor back
					if (pnl->cx > 0)
					{
						pnl->cx--;
					}
					else if (pnl->cy > 0)
					{
						pnl->cy--;
						pnl->cx = pw - 1;
					}
					// Clear the character at cursor position
					framewritechar_to(pbuf, pstride, ox + pnl->cx, oy + pnl->cy, ' ', fc, bc);
				}
				continue;
			}

			if (c < ' ' || c > 126)
				continue; // ignore non-printable / escape sequences

			if (nchars >= MAXSTRLEN)
				continue; // buffer full

			// Auto-scroll if cursor is past the panel bottom
			if (pnl->cy >= ph)
			{
				for (int sy = 1; sy < ph; sy++)
					memcpy(&pbuf[(oy + sy - 1) * pstride + ox],
						   &pbuf[(oy + sy) * pstride + ox],
						   pw * sizeof(uint16_t));
				for (int fx = 0; fx < pw; fx++)
					pbuf[(oy + ph - 1) * pstride + ox + fx] = bgfill;
				pnl->cy = ph - 1;
				pnl->cx = 0;
			}

			// Store character in buffer
			ibuf[nchars++] = c;

			// Write character to panel at cursor position
			framewritechar_to(pbuf, pstride, ox + pnl->cx, oy + pnl->cy, c, fc, bc);
			pnl->cx++;
			if (pnl->cx >= pw)
			{
				pnl->cx = 0;
				pnl->cy++;
			}
		}
		ibuf[nchars] = 0;

		// Advance cursor to next line after input
		pnl->cx = 0;
		pnl->cy++;

		// Restore LCD cursor before final render
		if (lcd_cursor_active && Option.DISPLAY_TYPE)
			frame_restore_lcd_cursor();

		// Final render
		int fchanged = frame_render();
		int screen_x = pnl->x1 + pnl->cx - (pnl->vbuf ? pnl->sx : 0);
		int screen_y = pnl->y1 + pnl->cy - (pnl->vbuf ? pnl->sy : 0);
		if (input_ov && input_ov->visible)
		{
			screen_x += input_ov->ox;
			screen_y += input_ov->oy;
		}
		SMoveCursor(screen_x, screen_y);
		if (fchanged)
			SSPrintString("\033[?25h");

		// Draw LCD cursor at final position and start blink cycle
		if (framecursor_on)
		{
			if (Option.DISPLAY_TYPE)
				frame_draw_lcd_cursor(screen_x, screen_y);
			lcd_cursor_blink_on = true;
			lcd_cursor_blink_time = time_us_64();
		}

		Option.DISPLAY_CONSOLE = save_console;

		// Assign to variable
		if (var_type & T_STR)
		{
			if (nchars > var_size)
				error("String too long");
			strcpy((char *)vp, (char *)ibuf);
			CtoM(vp);
		}
		else if (var_type & T_INT)
		{
			*((long long int *)vp) = strtoll((char *)ibuf, NULL, 10);
		}
		else
		{
			*((MMFLOAT *)vp) = (MMFLOAT)atof((char *)ibuf);
		}
	}
	else if ((p = checkstring(cmdline, (unsigned char *)"CLS")))
	{
		// FRAME CLS [panel_id]
		// Without panel_id: clears entire frame buffer, resets all panel cursors.
		// With panel_id:    clears only that panel's interior and resets its cursor.
		//                   If the panel has a vbuf, clears the entire virtual buffer.
		if (*p)
		{
			int panel_id = getint(p, 1, num_panels);
			if (!framepanels[panel_id - 1].active)
				error("Panel not active");
			FramePanel *pnl = &framepanels[panel_id - 1];
			uint16_t fill = ' ' | ((uint16_t)pnl->default_fc << 8) | ((uint16_t)pnl->default_bc << 12);
			if (pnl->vbuf)
			{
				// Clear entire virtual buffer
				for (int i = 0; i < pnl->vw * pnl->vh; i++)
					pnl->vbuf[i] = fill;
			}
			else
			{
				uint16_t *pbuf;
				int pstride;
				panel_buf(pnl, &pbuf, &pstride);
				for (int y = pnl->y1; y <= pnl->y2; y++)
				{
					for (int x = pnl->x1; x <= pnl->x2; x++)
					{
						pbuf[(y * pstride) + x] = fill;
					}
				}
			}
			pnl->cx = 0;
			pnl->cy = 0;
		}
		else
		{
			memset(frame, 0, framex * framey * sizeof(uint16_t));
			for (int i = 0; i < num_panels; i++)
			{
				framepanels[i].cx = 0;
				framepanels[i].cy = 0;
				// Also clear any vbufs
				if (framepanels[i].vbuf)
				{
					uint16_t fill = ' ' | ((uint16_t)framepanels[i].default_fc << 8) | ((uint16_t)framepanels[i].default_bc << 12);
					for (int j = 0; j < framepanels[i].vw * framepanels[i].vh; j++)
						framepanels[i].vbuf[j] = fill;
				}
			}
		}
	}
	else if ((p = checkstring(cmdline, (unsigned char *)"COLOUR")))
	{
		// FRAME COLOUR panel_id, fg [, bg]
		// Sets default foreground and optional background colour for a panel.
		getcsvalues(&p, 5);
		if (argc < 3)
			SyntaxError();
		int panel_id = getint(argv[0], 1, num_panels);
		if (!framepanels[panel_id - 1].active)
			error("Panel not active");
		FramePanel *pnl = &framepanels[panel_id - 1];
		pnl->default_fc = RGB121(getint(argv[2], 0, WHITE));
		if (argc >= 5 && *argv[4])
			pnl->default_bc = RGB121(getint(argv[4], 0, WHITE));
	}
	else if ((p = checkstring(cmdline, (unsigned char *)"CLEAR")))
	{
		memset(frame, 0, framex * framey * sizeof(uint16_t));
		free_overlays();
		// Free any vbufs
		for (int i = 0; i < num_panels; i++)
		{
			if (framepanels[i].vbuf)
				FreeMemorySafe((void **)&framepanels[i].vbuf);
		}
		FreeMemorySafe((void **)&framepanels);
		num_panels = 0;
		max_panels = 0;
	}
	else if ((p = checkstring(cmdline, (unsigned char *)"CLOSE")))
	{
		if (!frame)
			error("Frame does not exist");
		closeframe();
	}
	else if ((p = checkstring(cmdline, (unsigned char *)"WRITE")))
	{
		// Render changed cells to screen.
		unsigned char save_console = Option.DISPLAY_CONSOLE;
		if (Option.DISPLAY_TYPE)
			Option.DISPLAY_CONSOLE = 1;
		int sx = CurrentX / gui_font_width, sy = CurrentY / gui_font_height;
		// Restore old LCD cursor cell before render so outframe comparison is clean
		if (lcd_cursor_active && Option.DISPLAY_TYPE)
		{
			frame_restore_lcd_cursor();
			// Also fix outframe so frame_render sees a clean cell
			// (frame_draw_cell_at updated the LCD but outframe still has the true value)
		}
		int changed = frame_render();
		int cursor_x = -1, cursor_y = -1; // screen coords for cursor
		if (framecursor_on && frame_last_panel > 0 && frame_last_panel <= num_panels)
		{
			// Position serial cursor at the last-updated panel's logical cursor
			FramePanel *pnl = &framepanels[frame_last_panel - 1];
			if (pnl->active)
			{
				int cx_abs = pnl->x1 + pnl->cx - (pnl->vbuf ? pnl->sx : 0);
				int cy_abs = pnl->y1 + pnl->cy - (pnl->vbuf ? pnl->sy : 0);
				// If this panel belongs to a visible overlay, offset by overlay screen position
				FrameOverlay *ov = find_overlay_by_panel(frame_last_panel);
				if (ov && ov->visible)
				{
					cx_abs = ov->ox + pnl->x1 + pnl->cx - (pnl->vbuf ? pnl->sx : 0);
					cy_abs = ov->oy + pnl->y1 + pnl->cy - (pnl->vbuf ? pnl->sy : 0);
					// Check if a higher-z overlay obscures the cursor position
					bool obscured = false;
					for (int oi = 0; oi < num_overlays; oi++)
					{
						FrameOverlay *other = &frame_overlays[oi];
						if (other == ov || !other->visible || other->zorder <= ov->zorder)
							continue;
						if (cx_abs >= other->ox && cx_abs < other->ox + other->width &&
							cy_abs >= other->oy && cy_abs < other->oy + other->height)
						{
							obscured = true;
							break;
						}
					}
					if (!obscured)
					{
						SMoveCursor(cx_abs, cy_abs);
						SSPrintString("\033[?25h"); // show serial cursor
						cursor_x = cx_abs;
						cursor_y = cy_abs;
					}
					else
						SSPrintString("\033[?25l"); // hide cursor when obscured
				}
				else if (!ov)
				{
					// Regular panel (not an overlay)
					SMoveCursor(cx_abs, cy_abs);
					SSPrintString("\033[?25h");
					cursor_x = cx_abs;
					cursor_y = cy_abs;
				}
			}
			else if (changed)
				SMoveCursor(sx, sy);
		}
		else if (changed)
		{
			SMoveCursor(sx, sy);
			if (framecursor_on)
				SSPrintString("\033[?25h");
		}
		// Draw LCD inverted cursor at the computed position and start blink cycle
		if (framecursor_on && cursor_x >= 0)
		{
			if (Option.DISPLAY_TYPE)
				frame_draw_lcd_cursor(cursor_x, cursor_y);
			lcd_cursor_blink_on = true;
			lcd_cursor_blink_time = time_us_64();
		}
		// Restore colours after render
		SColour(gui_fcolour, 1);
		SColour(gui_bcolour, 0);
		Option.DISPLAY_CONSOLE = save_console;
	}
	else if ((p = checkstring(cmdline, (unsigned char *)"PANEL")))
	{
		// FRAME PANEL id, x, y, w, h
		// Manually define a panel at arbitrary frame buffer coordinates.
		getcsvalues(&p, 9);
		if (argc < 9)
			SyntaxError();
		int id = getint(argv[0], 1, framex * framey);
		int x = getint(argv[2], 0, framex - 1);
		int y = getint(argv[4], 0, framey - 1);
		int w = getint(argv[6], 1, framex - x);
		int h = getint(argv[8], 1, framey - y);
		ensure_panels(id);
		// Free any existing vbuf on this panel
		if (framepanels[id - 1].vbuf)
			FreeMemorySafe((void **)&framepanels[id - 1].vbuf);
		framepanels[id - 1].x1 = x;
		framepanels[id - 1].y1 = y;
		framepanels[id - 1].x2 = x + w - 1;
		framepanels[id - 1].y2 = y + h - 1;
		framepanels[id - 1].cx = 0;
		framepanels[id - 1].cy = 0;
		framepanels[id - 1].active = true;
		framepanels[id - 1].buffer = NULL;
		framepanels[id - 1].buf_stride = 0;
		framepanels[id - 1].vw = 0;
		framepanels[id - 1].vh = 0;
		framepanels[id - 1].sx = 0;
		framepanels[id - 1].sy = 0;
		framepanels[id - 1].default_fc = RGB121(gui_fcolour);
		framepanels[id - 1].default_bc = 0;
		if (id > num_panels)
			num_panels = id;
	}
	else if ((p = checkstring(cmdline, (unsigned char *)"OVERLAY")))
	{
		// FRAME OVERLAY panel_id, width, height [, colour [, DOUBLE]]
		// Creates an overlay with its own buffer and a border, registered as the given panel ID.
		// Width and height include the border. Panel interior is (w-2) x (h-2).
		int fc = gui_fcolour;
		bool dual = false;
		getcsvaluesbut(&p, 9, ARG_WORD(4));
		if (argc < 5)
			SyntaxError();
		int id = getint(argv[0], 1, framex * framey);
		int w = getint(argv[2], 3, framex);
		int h = getint(argv[4], 3, framey);
		if (argc >= 7 && *argv[6])
			fc = getint(argv[6], 0, WHITE);
		if (argc >= 9 && *argv[8])
		{
			if (checkstring(argv[8], (unsigned char *)"DOUBLE"))
				dual = true;
		}
		fc = RGB121(fc);
		// Check panel ID not already in use
		ensure_panels(id);
		if (framepanels[id - 1].active)
			error("Panel ID already in use");
		// Check overlay doesn't already exist for this ID
		if (find_overlay_by_panel(id))
			error("Overlay already exists");
		// Grow overlay array if needed
		if (num_overlays >= max_overlays)
		{
			int newmax = max_overlays + 8;
			FrameOverlay *nov = (FrameOverlay *)GetMemory(newmax * sizeof(FrameOverlay));
			if (frame_overlays)
			{
				memcpy(nov, frame_overlays, num_overlays * sizeof(FrameOverlay));
				FreeMemorySafe((void **)&frame_overlays);
			}
			memset(&nov[num_overlays], 0, (newmax - num_overlays) * sizeof(FrameOverlay));
			frame_overlays = nov;
			max_overlays = newmax;
		}
		// Allocate overlay buffer
		FrameOverlay *ov = &frame_overlays[num_overlays];
		ov->buffer = (uint16_t *)GetMemory(w * h * sizeof(uint16_t));
		memset(ov->buffer, 0, w * h * sizeof(uint16_t));
		ov->width = w;
		ov->height = h;
		ov->panel_id = id;
		ov->ox = 0;
		ov->oy = 0;
		ov->visible = false;
		ov->zorder = 0;
		num_overlays++;
		// Draw border into the overlay buffer
		// Top-left corner
		framewritechar_to(ov->buffer, w, 0, 0, dual ? c_d_topleft : c_topleft, fc, 0);
		// Top-right corner
		framewritechar_to(ov->buffer, w, w - 1, 0, dual ? c_d_topright : c_topright, fc, 0);
		// Bottom-left corner
		framewritechar_to(ov->buffer, w, 0, h - 1, dual ? c_d_bottomleft : c_bottomleft, fc, 0);
		// Bottom-right corner
		framewritechar_to(ov->buffer, w, w - 1, h - 1, dual ? c_d_bottomright : c_bottomright, fc, 0);
		// Top and bottom horizontal lines
		for (int bx = 1; bx < w - 1; bx++)
		{
			framewritechar_to(ov->buffer, w, bx, 0, dual ? c_d_horizontal : c_horizontal, fc, 0);
			framewritechar_to(ov->buffer, w, bx, h - 1, dual ? c_d_horizontal : c_horizontal, fc, 0);
		}
		// Left and right vertical lines
		for (int by = 1; by < h - 1; by++)
		{
			framewritechar_to(ov->buffer, w, 0, by, dual ? c_d_vertical : c_vertical, fc, 0);
			framewritechar_to(ov->buffer, w, w - 1, by, dual ? c_d_vertical : c_vertical, fc, 0);
		}
		// Register as a panel â€” interior is inside the border
		framepanels[id - 1].x1 = 1;
		framepanels[id - 1].y1 = 1;
		framepanels[id - 1].x2 = w - 2;
		framepanels[id - 1].y2 = h - 2;
		framepanels[id - 1].cx = 0;
		framepanels[id - 1].cy = 0;
		framepanels[id - 1].active = true;
		framepanels[id - 1].buffer = ov->buffer;
		framepanels[id - 1].buf_stride = w;
		framepanels[id - 1].default_fc = RGB121(gui_fcolour);
		framepanels[id - 1].default_bc = 0;
		// Fill interior with opaque spaces
		for (int fy = 1; fy < h - 1; fy++)
			for (int fx = 1; fx < w - 1; fx++)
				ov->buffer[fy * w + fx] = ' ';
		if (id > num_panels)
			num_panels = id;
	}
	else if ((p = checkstring(cmdline, (unsigned char *)"SHOW")))
	{
		// FRAME SHOW panel_id, x, y
		// Shows an overlay at position (x, y) on the main frame.
		getcsvalues(&p, 5);
		if (argc < 5)
			SyntaxError();
		int id = getint(argv[0], 1, num_panels);
		int x = getint(argv[2], 0, framex - 1);
		int y = getint(argv[4], 0, framey - 1);
		FrameOverlay *ov = find_overlay_by_panel(id);
		if (!ov)
			error("Not an overlay panel");
		ov->ox = x;
		ov->oy = y;
		ov->visible = true;
		ov->zorder = ++overlay_zcounter;
		frame_last_panel = id; // bring cursor focus to shown overlay
	}
	else if ((p = checkstring(cmdline, (unsigned char *)"HIDE")))
	{
		// FRAME HIDE panel_id
		// Hides an overlay.
		int id = getint(p, 1, num_panels);
		FrameOverlay *ov = find_overlay_by_panel(id);
		if (!ov)
			error("Not an overlay panel");
		ov->visible = false;
		if (frame_last_panel == id)
		{
			frame_last_panel = 0; // cursor was on this overlay; clear it
			if (Option.DISPLAY_TYPE && lcd_cursor_active)
			{
				unsigned char sc = Option.DISPLAY_CONSOLE;
				Option.DISPLAY_CONSOLE = 1;
				frame_restore_lcd_cursor();
				SColour(gui_fcolour, 1);
				SColour(gui_bcolour, 0);
				Option.DISPLAY_CONSOLE = sc;
			}
		}
	}
	else if ((p = checkstring(cmdline, (unsigned char *)"VBUF")))
	{
		// FRAME VBUF panel_id, vwidth, vheight
		// Allocate a virtual buffer larger than the visible panel area.
		// Content is written into the vbuf; a viewport is flushed to the
		// frame/overlay buffer before rendering.
		getcsvalues(&p, 5);
		if (argc < 5)
			SyntaxError();
		int id = getint(argv[0], 1, num_panels);
		if (id > num_panels || !framepanels[id - 1].active)
			error("Panel not active");
		int vw = getint(argv[2], 1, 10000);
		int vh = getint(argv[4], 1, 10000);
		FramePanel *pnl = &framepanels[id - 1];
		// Free any previous vbuf
		if (pnl->vbuf)
			FreeMemorySafe((void **)&pnl->vbuf);
		pnl->vbuf = (uint16_t *)GetMemory(vw * vh * sizeof(uint16_t));
		pnl->vw = vw;
		pnl->vh = vh;
		pnl->sx = 0;
		pnl->sy = 0;
		// Fill with spaces using panel default colours
		uint16_t blank = ' ' | ((uint16_t)pnl->default_fc << 8) | ((uint16_t)pnl->default_bc << 12);
		for (int i = 0; i < vw * vh; i++)
			pnl->vbuf[i] = blank;
		// Reset cursor
		pnl->cx = 0;
		pnl->cy = 0;
	}
	else if ((p = checkstring(cmdline, (unsigned char *)"SCROLL")))
	{
		// FRAME SCROLL panel_id, sx, sy
		// Set the viewport scroll offset for a vbuf panel.
		getcsvalues(&p, 5);
		if (argc < 5)
			SyntaxError();
		int id = getint(argv[0], 1, num_panels);
		if (id > num_panels || !framepanels[id - 1].active)
			error("Panel not active");
		FramePanel *pnl = &framepanels[id - 1];
		if (!pnl->vbuf)
			error("Panel has no virtual buffer");
		int pw = pnl->x2 - pnl->x1 + 1;
		int ph = pnl->y2 - pnl->y1 + 1;
		int sx = getint(argv[2], 0, pnl->vw - pw);
		int sy = getint(argv[4], 0, pnl->vh - ph);
		pnl->sx = sx;
		pnl->sy = sy;
	}
	else if ((p = checkstring(cmdline, (unsigned char *)"DESTROY")))
	{
		// FRAME DESTROY panel_id
		// Destroys an overlay and frees its resources.
		int id = getint(p, 1, num_panels);
		FrameOverlay *ov = find_overlay_by_panel(id);
		if (!ov)
			error("Not an overlay panel");
		// Free vbuf if present
		if (framepanels[id - 1].vbuf)
			FreeMemorySafe((void **)&framepanels[id - 1].vbuf);
		FreeMemorySafe((void **)&ov->buffer);
		framepanels[id - 1].active = false;
		framepanels[id - 1].buffer = NULL;
		// Remove from overlay array by shifting
		int idx = ov - frame_overlays;
		for (int i = idx; i < num_overlays - 1; i++)
			frame_overlays[i] = frame_overlays[i + 1];
		num_overlays--;
	}
	else
	{
		// Legacy: FRAME x, y, text$ [, fc [, bc]]
		int bc = 0, fc = gui_fcolour;
		getcsvalues(&cmdline, 9);
		if (argc < 5)
			SyntaxError();
		int x = getint(argv[0], 0, framex - 1);
		int y = getint(argv[2], 0, framey - 1);
		p = getCstring(argv[4]);
		if (argc >= 7 && *argv[6])
			fc = getint(argv[6], 0, WHITE);
		if (argc == 9)
			bc = RGB121(getint(argv[8], 0, WHITE));
		int l = strlen((char *)p);
		fc = RGB121(fc);
		while (l--)
		{
			if (x == framex)
			{
				y++;
				x = 0;
			}
			if (y == framey)
				return;
			framewritechar(x++, y, *p++, fc, bc);
		}
	}
}

// ============================================================================
// FRAME() query function
// ============================================================================
void MIPS16 fun_frame(void)
{
	unsigned char *tp;

	// FRAME(WIDTH) - frame width in characters
	if (checkstring(ep, (unsigned char *)"WIDTH"))
	{
		iret = framex;
		targ = T_INT;
		return;
	}
	// FRAME(HEIGHT) - frame height in characters
	else if (checkstring(ep, (unsigned char *)"HEIGHT"))
	{
		iret = framey;
		targ = T_INT;
		return;
	}
	// FRAME(PANELS) - number of active panels
	else if (checkstring(ep, (unsigned char *)"PANELS"))
	{
		int count = 0;
		for (int i = 0; i < num_panels; i++)
			if (framepanels[i].active)
				count++;
		iret = count;
		targ = T_INT;
		return;
	}
	// FRAME(OVERLAYS) - number of overlays
	else if (checkstring(ep, (unsigned char *)"OVERLAYS"))
	{
		iret = num_overlays;
		targ = T_INT;
		return;
	}
	// FRAME(PW id) - panel interior width
	else if ((tp = checkstring(ep, (unsigned char *)"PW")))
	{
		int id = (int)getint(tp, 1, num_panels);
		if (!framepanels[id - 1].active)
			error("Panel % not active", id);
		iret = framepanels[id - 1].x2 - framepanels[id - 1].x1 + 1;
		targ = T_INT;
		return;
	}
	// FRAME(PH id) - panel interior height
	else if ((tp = checkstring(ep, (unsigned char *)"PH")))
	{
		int id = (int)getint(tp, 1, num_panels);
		if (!framepanels[id - 1].active)
			error("Panel % not active", id);
		iret = framepanels[id - 1].y2 - framepanels[id - 1].y1 + 1;
		targ = T_INT;
		return;
	}
	// FRAME(PX id) - panel cursor X position
	else if ((tp = checkstring(ep, (unsigned char *)"PX")))
	{
		int id = (int)getint(tp, 1, num_panels);
		if (!framepanels[id - 1].active)
			error("Panel % not active", id);
		iret = framepanels[id - 1].cx;
		targ = T_INT;
		return;
	}
	// FRAME(PY id) - panel cursor Y position
	else if ((tp = checkstring(ep, (unsigned char *)"PY")))
	{
		int id = (int)getint(tp, 1, num_panels);
		if (!framepanels[id - 1].active)
			error("Panel % not active", id);
		iret = framepanels[id - 1].cy;
		targ = T_INT;
		return;
	}
	// FRAME(FC id) - panel default foreground colour
	else if ((tp = checkstring(ep, (unsigned char *)"FC")))
	{
		int id = (int)getint(tp, 1, num_panels);
		if (!framepanels[id - 1].active)
			error("Panel % not active", id);
		iret = framepanels[id - 1].default_fc;
		targ = T_INT;
		return;
	}
	// FRAME(BC id) - panel default background colour
	else if ((tp = checkstring(ep, (unsigned char *)"BC")))
	{
		int id = (int)getint(tp, 1, num_panels);
		if (!framepanels[id - 1].active)
			error("Panel % not active", id);
		iret = framepanels[id - 1].default_bc;
		targ = T_INT;
		return;
	}
	// FRAME(ACTIVE id) - whether panel is active (1/0)
	else if ((tp = checkstring(ep, (unsigned char *)"ACTIVE")))
	{
		int id = (int)getint(tp, 1, num_panels);
		iret = framepanels[id - 1].active ? 1 : 0;
		targ = T_INT;
		return;
	}
	// FRAME(VISIBLE id) - whether overlay is visible (1/0)
	else if ((tp = checkstring(ep, (unsigned char *)"VISIBLE")))
	{
		int id = (int)getint(tp, 1, num_panels);
		FrameOverlay *ov = find_overlay_by_panel(id);
		if (!ov)
			error("Panel % is not an overlay", id);
		iret = ov->visible ? 1 : 0;
		targ = T_INT;
		return;
	}
	// FRAME(CELL x, y) - read cell from main frame (returns raw uint16_t)
	else if ((tp = checkstring(ep, (unsigned char *)"CELL")))
	{
		getcsargs(&tp, 3);
		int x = (int)getint(argv[0], 0, framex - 1);
		int y = (int)getint(argv[2], 0, framey - 1);
		iret = framegetchar(x, y);
		targ = T_INT;
		return;
	}
	// FRAME(PCELL id, x, y) - read cell from panel buffer
	// For vbuf panels, reads from the virtual buffer (full virtual coords).
	else if ((tp = checkstring(ep, (unsigned char *)"PCELL")))
	{
		getcsargs(&tp, 5);
		int id = (int)getint(argv[0], 1, num_panels);
		if (!framepanels[id - 1].active)
			error("Panel % not active", id);
		FramePanel *pnl = &framepanels[id - 1];
		uint16_t *buf;
		int stride;
		panel_buf(pnl, &buf, &stride);
		int ox, oy, pw, ph;
		panel_write_geometry(pnl, &ox, &oy, &pw, &ph);
		int x = (int)getint(argv[2], 0, pw - 1);
		int y = (int)getint(argv[4], 0, ph - 1);
		iret = buf[(oy + y) * stride + (ox + x)];
		targ = T_INT;
		return;
	}
	// FRAME(VW id) - virtual buffer width (0 if no vbuf)
	else if ((tp = checkstring(ep, (unsigned char *)"VW")))
	{
		int id = (int)getint(tp, 1, num_panels);
		if (!framepanels[id - 1].active)
			error("Panel % not active", id);
		iret = framepanels[id - 1].vbuf ? framepanels[id - 1].vw : 0;
		targ = T_INT;
		return;
	}
	// FRAME(VH id) - virtual buffer height (0 if no vbuf)
	else if ((tp = checkstring(ep, (unsigned char *)"VH")))
	{
		int id = (int)getint(tp, 1, num_panels);
		if (!framepanels[id - 1].active)
			error("Panel % not active", id);
		iret = framepanels[id - 1].vbuf ? framepanels[id - 1].vh : 0;
		targ = T_INT;
		return;
	}
	// FRAME(SX id) - scroll X offset (0 if no vbuf)
	else if ((tp = checkstring(ep, (unsigned char *)"SX")))
	{
		int id = (int)getint(tp, 1, num_panels);
		if (!framepanels[id - 1].active)
			error("Panel % not active", id);
		iret = framepanels[id - 1].vbuf ? framepanels[id - 1].sx : 0;
		targ = T_INT;
		return;
	}
	// FRAME(SY id) - scroll Y offset (0 if no vbuf)
	else if ((tp = checkstring(ep, (unsigned char *)"SY")))
	{
		int id = (int)getint(tp, 1, num_panels);
		if (!framepanels[id - 1].active)
			error("Panel % not active", id);
		iret = framepanels[id - 1].vbuf ? framepanels[id - 1].sy : 0;
		targ = T_INT;
		return;
	}
	// FRAME(INKEY) - frame-aware non-blocking key read (returns string like INKEY$)
	else if (checkstring(ep, (unsigned char *)"INKEY"))
	{
		if (!frame)
			error("Frame not created");

		// Animate cursor blink if cursor is enabled and we know which panel
		if (framecursor_on && frame_last_panel > 0 && frame_last_panel <= num_panels)
		{
			FramePanel *pnl = &framepanels[frame_last_panel - 1];
			if (pnl->active)
			{
				int cx_abs = pnl->x1 + pnl->cx - (pnl->vbuf ? pnl->sx : 0);
				int cy_abs = pnl->y1 + pnl->cy - (pnl->vbuf ? pnl->sy : 0);
				FrameOverlay *ov = find_overlay_by_panel(frame_last_panel);
				if (ov && ov->visible)
				{
					cx_abs += ov->ox;
					cy_abs += ov->oy;
				}
				frame_blink_cursor(cx_abs, cy_abs);
			}
		}

		sret = GetTempStrMemory();
		int c = MMInkey();
		if (c != -1)
		{
			sret[0] = 1; // length
			sret[1] = c; // character
		}
		targ = T_STR;
		return;
	}
	else
		error("Unknown FRAME function");
}
#endif
#ifdef rp2350
void parse_and_strip(char *string, int *dims, char *bounds)
{
#else
void parse_and_strip(char *string, short *dims, char *bounds)
{
#endif
	// Initialize dims to zero
	for (int i = 0; i < MAXDIM; i++)
	{
		dims[i] = 0;
	}
	char *open = strchr(string, '(');

	strcpy(bounds, string);
	if (open)
	{
		// split the bracketed list with makeargs(), which steps over nested brackets, function
		// tokens and strings (finding the first ')' and splitting at every comma did not - issue #105)
		unsigned char *tp = (unsigned char *)open;
		int n = open - string + 1;
		getargs(&tp, MAXDIM * 2, (unsigned char *)"(,");
		if ((argc & 1) == 0)
			SyntaxError();
		for (int i = 0; i < argc; i += 2)
		{ // each bound is evaluated once: bounds gets the name with them as numbers, to make the new array from
			long long int b = getinteger(argv[i]);
			dims[i / 2] = DimEncode(b);
			if (i)
				bounds[n++] = ',';
			IntToStr(bounds + n, b, 10);
			n += strlen(bounds + n);
		}
		strcpy(bounds + n, ")");

		// Replace with name()
		strcpy(open + 1, ")");
	}
}
#ifdef rp2350
bool array_comp(int in[MAXDIM], int out[MAXDIM])

#else
bool array_comp(short in[MAXDIM], short out[MAXDIM])

#endif
{
	int last_in = -1, last_out = -1;

	// Find last non-zero index in each array
	for (int i = MAXDIM - 1; i >= 0; i--)
	{
		if (last_in == -1 && in[i] != 0)
			last_in = i;
		if (last_out == -1 && out[i] != 0)
			last_out = i;
	}

	// If positions of last non-zero differ, not allowed
	if (last_in != last_out)
		return false;

	// If both arrays are all zeros, they are identical
	if (last_in == -1)
		return true;

	// Compare all elements except at the last non-zero index
	for (int i = 0; i < MAXDIM; i++)
	{
		if (i == last_in)
			continue; // allow difference at the last non-zero
		if (in[i] != out[i])
			return false;
	}

	return true;
}

void MIPS16 cmd_redim(void)
{
    THREADS_NONE(); // (every thread's variables: Thread.c)
	EraseAllowed();
#ifdef rp2350
	int dims[MAXDIM] = {0}, newdims[MAXDIM] = {0};
#else
	short dims[MAXDIM] = {0}, newdims[MAXDIM] = {0};
#endif
	uint8_t *oldmemory = NULL, *newmemory;
	int oldsize = 0, newsize = 0;
	int length = -1;
#ifdef STRUCTENABLED
	int structIdx = -1;
#endif
	unsigned char *tp;
	unsigned char old[STRINGSIZE];	  // a whole argument: the name and its dimension expressions
	unsigned char bounds[STRINGSIZE]; // the name with its new bounds as numbers (issue #105)
	int preserve = ((tp = checkstring(cmdline, (unsigned char *)"PRESERVE")) ? 1 : 0);
	if (tp == NULL)
		tp = cmdline;
	{
		getcsargs(&tp, MAX_ARG_COUNT);
		for (int i = 0; i < argc; i += 2)
		{ // step through the arguments
			strcpy((char *)old, (char *)argv[i]); // argv[i] is shorter than a line
			parse_and_strip((char *)old, newdims, (char *)bounds);
			findvar(old, V_FIND | V_NOFIND_ERR | V_EMPTY_OK);
			if (VREC(g_VarIndex)->type & T_STR)
				length = VREC(g_VarIndex)->size;
#ifdef STRUCTENABLED
			if (VREC(g_VarIndex)->type & T_STRUCT)
				structIdx = (int)VREC(g_VarIndex)->size; // Save struct type index
#endif
			if (DimIsScalar(RAW_DIM((*VREC(g_VarIndex)), 0)))
				error("$ is not an array ", argv[i]);
			int type = TypeMask(VREC(g_VarIndex)->type);
			if (DimIsRealArray(RAW_DIM((*VREC(g_VarIndex)), 0)))
			{
				oldmemory = VREC(g_VarIndex)->val.s;
				oldsize = MemSize(oldmemory);
				for (int i = 0; i < MAXDIM; i++)
				{
					dims[i] = RAW_DIM((*VREC(g_VarIndex)), i);
				}
				if (!array_comp(dims, newdims) && preserve)
					error("Only the last array index can be changed");
			}
			uint32_t addr = erase((char *)old, (preserve ? true : false));
			if (type & T_STR)
			{
				unsigned char *newstring = GetTempStrMemory();
				strcpy((char *)newstring, (char *)bounds);
				strcat((char *)newstring, " LENGTH ");
				IntToStr((char *)&newstring[strlen((char *)newstring)], length, 10);
				// T_IMPLIED is required: TypeMask() strips it, and without it findvar
				// falls back to DefaultType for a name carrying no type suffix.
				findvar(newstring, type | T_IMPLIED | V_FIND | V_DIM_VAR);
			}
#ifdef STRUCTENABLED
			else if (type & T_STRUCT)
			{
				// Strip "AS structtype" from the argument - find and terminate at AS token
				unsigned char *vararg = GetTempStrMemory();
				strcpy((char *)vararg, (char *)bounds);
				unsigned char *asp = skipvar(vararg, false);
				while (*asp && *asp != tokenAS)
					asp++;
				if (*asp == tokenAS)
					*asp = 0;			 // Terminate string before AS
				g_StructArg = structIdx; // Set struct type for findvar
				findvar(vararg, type | T_IMPLIED | V_FIND | V_DIM_VAR);
				g_StructArg = -1; // Reset
			}
#endif
			else
				// Ditto: "a(5)" has no suffix, so without T_IMPLIED findvar recreates
				// the array as DefaultType (float) whatever it was declared as. An
				// INTEGER array then reads its preserved bits back as doubles.
				findvar(bounds, type | T_IMPLIED | V_FIND | V_DIM_VAR);
			newmemory = VREC(g_VarIndex)->val.s;
			newsize = MemSize(VREC(g_VarIndex)->val.s);
			if (preserve)
			{
				if (newsize < oldsize)
					oldsize = newsize;
				memcpy(newmemory, oldmemory, oldsize);
				// Check if in heap
				if (addr >= (uint32_t)MMHeap && addr < (uint32_t)MMHeap + heap_memory_size)
				{
					FreeMemorySafe((void **)&addr);
				}
#ifdef rp2350
				else if (addr >= (uint32_t)PSRAMbase && addr < (uint32_t)PSRAMbase + PSRAMsize)
				{
					FreeMemorySafe((void **)&addr);
				}
#endif
			}
		}
	}
}
void MIPS16 cmd_erase(void)
{
	THREADS_NONE(); // (every thread's variables: Thread.c)
	EraseAllowed(); // (nor in a FUNCTION: the statement that called it may have the address of the variable's data)
	int i;
	char p[MAXVARLEN + 1];
	getcsargs(&cmdline, (MAX_ARG_COUNT * 2) - 1); // macro must be the first executable stmt in a block
	if ((argc & 0x01) == 0)
		StandardError(2);
	for (i = 0; i < argc; i += 2)
	{
		strcpy((char *)p, (char *)argv[i]);
		if (*argv[i] & 0x80)
			error("You can't erase an in-built function");
		erase(p, false);
	}
}

void cmd_endfun(void)
{
	checkend(cmdline);
	if (gosubindex == 0 || gosubstack[gosubindex - 1] != NULL)
		error("Nothing to return to");
	nextstmt = (unsigned char *)"\0\0\0"; // now terminate this run of ExecuteProgram()
}

/* DATA is one flat space: the program first, then the library.  When a scan
   runs off the end of the program, carry on at LibMemory instead of giving up
   - a program may keep its DATA in the library, and a library routine's own
   DATA is reachable no other way (NextDataLine is always primed to ProgMemory
   by ClearStack).  Not the reverse: once the scan is in the library the next
   end really is the end.  Returns true if the scan was moved. */
static int DataFallToLibrary(unsigned char **p, unsigned char **lineptr)
{
	if (!LibPresent() || LibMemory == NULL)
		return 0;
	if (*p >= LibMemory && *p < LibMemory + MAX_PROG_SIZE)
		return 0; // already scanning the library
	if (LibMemory[0] == 0 || LibMemory[0] == 0xff)
		return 0; // no library saved
	*p = *lineptr = LibMemory;
	return 1;
}

// a DATA item's text q into the string s, which holds size characters: made in a buffer, as the item can be longer than s
// (it was written straight into s, over what followed, and its length checked after that: a long one stopped the computer)
static void MIPS16 __attribute__((noinline)) ReadString(unsigned char *q, unsigned char *s, int size)
{
	unsigned char buf[STRINGSIZE];
	int i, k, n = 0, quoted = *q == '"';
	if (quoted)
		q++;
	while (*q && *q != (quoted ? '"' : '\''))
	{
		if (n == MAXSTRLEN)
			error("String too long");
		if (!quoted)
		{
			if (*q < 0x20 || *q >= 0x7f)
				error("Invalid character");
			buf[++n] = *q++; // copy up to the comma
		}
		else if (*q != '\\' || q[1] == '"' || q[1] == 0 || !OptionEscape)
			buf[++n] = *q++;
		else if ((isdigit(q[1]) && isdigit(q[2]) && isdigit(q[3])) || (q[1] == '&' && isxdigit(q[2]) && isxdigit(q[3])))
		{ // the escape sequences, as getvalue reads them
			if (q[1] == '&')
				for (i = 0, k = 2; k < 4; k++)
					i = i << 4 | (mytoupper(q[k]) >= 'A' ? mytoupper(q[k]) - 'A' + 10 : q[k] - '0');
			else
				i = (q[1] - '0') * 100 + (q[2] - '0') * 10 + q[3] - '0';
			if (i == 0)
				StandardErrorParamS(46, "$");
			buf[++n] = i;
			q += 4;
		}
		else
		{
			const char *from = "abefnqrtv", *to = "\a\b\e\f\n\"\r\t\v", *at = strchr(from, q[1]);
			buf[++n] = at ? to[at - from] : q[1]; // (\\ is \, and \& without two hex digits the & itself)
			q += 2;
		}
	}
	if (memchr(buf + 1, 0, n))
		n = strlen((char *)buf + 1); // (\256 is a zero, and ends the text as in getvalue)
	if (n > size)
		error("String too long");
	*buf = n;
	memcpy(s, buf, n + 1);
}

void MIPS16 cmd_read(void)
{
	int i, j, k, card;
	unsigned char *p, *lineptr = NULL, *ptr;
	unsigned short datatoken;
	int vcnt, vidx, num_to_read = 0;
	if (checkstring(cmdline, (unsigned char *)"SAVE"))
	{
		if (restorepointer == RestoreLimit - 1)
			error((char *)"Too many saves");
		datastore[restorepointer].SaveNextDataLine = NextDataLine;
		datastore[restorepointer].SaveNextData = NextData;
		restorepointer++;
		return;
	}
	if (checkstring(cmdline, (unsigned char *)"RESTORE"))
	{
		if (!restorepointer)
			error((char *)"Nothing to restore");
		restorepointer--;
		NextDataLine = datastore[restorepointer].SaveNextDataLine;
		NextData = datastore[restorepointer].SaveNextData;
		return;
	}
	getcsargs(&cmdline, (MAX_ARG_COUNT * 2) - 1); // macro must be the first executable stmt in a block
	if (argc == 0)
		SyntaxError();
	;
	// first find each variable, once (it was twice, and called a FUNCTION in an index twice), count the elements and do
	// the syntax checking
	struct readarg
	{
		char *ptr;
		int type, size, card;
	} *arg = GetTempMemory(((argc + 1) / 2) * sizeof(struct readarg)), *a = arg;
	for (vcnt = i = 0; i < argc; i++)
	{
		if (i & 0x01)
		{
			if (*argv[i] != ',')
				SyntaxError();
			;
		}
		else
		{
			a->ptr = findvar(argv[i], V_FIND | V_EMPTY_OK);
			if (VREC(g_VarIndex)->type & T_CONST)
				StandardError(22);
			a->type = TypeMask(VREC(g_VarIndex)->type);
			a->size = VREC(g_VarIndex)->size;
#ifdef STRUCTENABLED
			if (g_StructMemberType != 0)
			{
				if (emptyarray)
					StandardError(47); // pts().x: the step from element to element would be the member's size, not the structure's
				a->type = TypeMask(g_StructMemberType);
				if (g_StructMemberType & T_STR)
					a->size = g_StructMemberSize;
			}
#endif
			card = 1;
			if (emptyarray)
			{ // empty array
				for (k = 0; k < MAXDIM; k++)
				{
					j = (DimUpper(RAW_DIM((*VREC(g_VarIndex)), k)) - g_OptionBase + 1);
					if (j)
						card *= j;
				}
			}
			(a++)->card = card;
			num_to_read += card;
		}
	}
	char **vtbl = GetTempMemory(num_to_read * sizeof(char *));
	int *vtype = GetTempMemory(num_to_read * sizeof(int));
	int *vsize = GetTempMemory(num_to_read * sizeof(int));
	// step through the arguments and save the pointer and type
	for (a = arg, vcnt = i = 0; i < argc; i += 2, a++)
	{
		ptr = (unsigned char *)a->ptr;
		for (k = 0; k < a->card; k++)
		{
			if (k)
				ptr += (a->type & (T_INT | T_NBR)) ? 8 : a->size + 1;
			vtbl[vcnt] = (char *)ptr;
			vtype[vcnt] = a->type;
			vsize[vcnt] = a->size;
			vcnt++;
		}
	}

	// setup for a search through the whole memory
	vidx = 0;
	datatoken = GetCommandValue((unsigned char *)"Data");
	p = lineptr = NextDataLine;
	if (*p == 0xff && !DataFallToLibrary(&p, &lineptr))
		error("No DATA to read"); // error if there is no program

	// search looking for a DATA statement.  We keep returning to this point until all the data is found
search_again:
	while (1)
	{
		if (*p == 0)
			p++; // if it is at the end of an element skip the zero marker
		if (*p == 0 /* || *p == 0xff*/)
		{
			// end of this region - fall through to the library, or give up
			if (!DataFallToLibrary(&p, &lineptr))
				error("No DATA to read");
			continue;
		}
		if (*p == T_NEWLINE)
		{
			lineptr = p;
			p += T_NEWLINE_HDR;
		}
		if (*p == T_LINENBR)
			p += 3;
		skipspace(p);
		if (*p == T_LABEL)
		{				   // if there is a label here
			p += p[1] + 2; // skip over the label
			skipspace(p);  // and any following spaces
		}
		CommandToken tkn = commandtbl_at(p);
		if (tkn == datatoken)
			break; // found a DATA statement
		while (*p)
			p++; // look for the zero marking the start of the next element
	}
	NextDataLine = lineptr;
	p += sizeof(CommandToken); // step over the token
	skipspace(p);
	if (!*p || *p == '\'')
	{
		CurrentLinePtr = lineptr;
		error("No DATA to read");
	}

	// we have a DATA statement, first split the line into arguments
	{ // new block, the macro must be the first executable stmt in a block
		getcsargs(&p, (MAX_ARG_COUNT * 2) - 1);
		if ((argc & 1) == 0)
		{
			CurrentLinePtr = lineptr;
			SyntaxError();
			;
		}
		// now step through the variables on the READ line and get their new values from the argument list
		// we set the line number to the number of the DATA stmt so that any errors are reported correctly
		while (vidx < vcnt)
		{
			// check that there is some data to read if not look for another DATA stmt
			if (NextData > argc)
			{
				skipline(p);
				NextData = 0;
				goto search_again;
			}
			CurrentLinePtr = lineptr;
			int item = NextData; // (a FUNCTION in the item can READ and RESTORE: this READ goes on from its own place)
			if (vtype[vidx] & T_STR)
				ReadString(argv[item], (unsigned char *)vtbl[vidx], vsize[vidx]);
			else if (vtype[vidx] & T_INT)
				*((long long int *)vtbl[vidx]) = getinteger(argv[item]); // much easier if integer variable
			else
				*((MMFLOAT *)vtbl[vidx]) = getnumber(argv[item]); // same for numeric variable

			vidx++;
			NextDataLine = lineptr;
			NextData = item + 2;
		}
	}
}

void cmd_call(void)
{
	int i;
	unsigned char *p = getCstring(cmdline); // get the command we want to call
	unsigned char *q = skipexpression(cmdline);
	if (*q == ',')
		q++;
	i = FindSubFun(p, false); // it could be a defined command
	strcat((char *)p, " ");
	strcat((char *)p, (char *)q);
	if (i >= 0)
	{ // >= 0 means it is a user defined command
		DefinedSubFun(false, p, i, NULL, NULL, NULL, NULL);
	}
	else
		error("Unknown user subroutine");
}

void MIPS16 cmd_restore(void)
{
	if (*cmdline == 0 || *cmdline == '\'')
	{
		if (CurrentLinePtr >= ProgMemory && CurrentLinePtr < ProgMemory + MAX_PROG_SIZE)
			NextDataLine = ProgMemory;
		else
			NextDataLine = LibMemory;
		NextData = 0;
	}
	else
	{
		skipspace(cmdline);
		if (*cmdline == '"')
		{
			NextDataLine = findlabel(getCstring(cmdline));
			NextData = 0;
		}
		else if (isdigit(*cmdline) || *cmdline == GetTokenValue((unsigned char *)"+") || *cmdline == GetTokenValue((unsigned char *)"-") || *cmdline == '.')
		{
			NextDataLine = findline(getinteger(cmdline), true); // try for a line number
			NextData = 0;
		}
		else
		{
			/* A bare name is a label, or else a variable; anything else is an expression: a string is a
			   label, a number a line (issue #103).  The target changes at run time; never cache.  (findvar
			   cannot be used to probe: it raises on a function's token, an array without its index...) */
			unsigned char *e = skipvar(cmdline, true), *q = e, *lp = NULL;
			skipspace(q);
			int bare = isnamestart(*cmdline) && isnamechar(e[-1]) && (*q == 0 || *q == '\'');
			if (bare && (lp = LabelFind(cmdline)) != NULL)
				NextDataLine = lp;
			else if (bare && findvar(cmdline, V_NOFIND_NULL) == NULL)
				NextDataLine = findlabel(cmdline); // neither: "Cannot find label"
			else
			{
				MMFLOAT f = 0;
				long long int i64 = 0;
				unsigned char *s = NULL;
				int t = T_NOTYPE;
				evaluate(cmdline, &f, &i64, &s, &t, false);
				if (t & T_STR)
				{
					unsigned char label[MAXSTRLEN + 1];
					Mstrcpy(label, s);
					NextDataLine = findlabel(MtoC(label));
				}
				else
					NextDataLine = findline((t & T_NBR) ? FloatToInt64(f) : i64, true);
			}
			NextData = 0;
		}
	}
}

void cmd_lineinput(void)
{
	unsigned char *vp;
	int i, fnbr;
	getargs(&cmdline, 3, (unsigned char *)",;"); // this is a macro and must be the first executable stmt
	if (argc == 0 || argc == 2)
		SyntaxError();
	;

	i = 0;
	fnbr = 0;
	if (argc == 3)
	{
		// is the first argument a file number specifier?  If so, get it
		if (*argv[0] == '#' && *argv[1] == ',')
		{
			argv[0]++;
			fnbr = getinteger(argv[0]);
		}
		else
		{
			// is the first argument a prompt?  if so, print it otherwise there are too many arguments
			if (*argv[1] != ',' && *argv[1] != ';')
				SyntaxError();
			;
			MMfputs((unsigned char *)getstring(argv[0]), 0);
		}
		i = 2;
	}

	if (argc - i != 1)
		SyntaxError();
	;
	vp = findvar(argv[i], V_FIND);
	if (VREC(g_VarIndex)->type & T_CONST)
		StandardError(22);
	int linp_vtype = VREC(g_VarIndex)->type;
	int linp_size = VREC(g_VarIndex)->size;
#ifdef STRUCTENABLED
	if (g_StructMemberType != 0)
	{
		linp_vtype = g_StructMemberType;
		if (g_StructMemberType & T_STR)
			linp_size = g_StructMemberSize;
	}
#endif
	if (!(linp_vtype & T_STR))
		StandardError(6);
#ifdef USE_THREADS
	{ // (as INPUT's: a line of its own while it waits, Thread.c)
		unsigned char *line = GetTempStrMemory();
		MMgetline(fnbr, (char *)line);
		memcpy(inpbuf, line, STRINGSIZE);
	}
#else
	MMgetline(fnbr, (char *)inpbuf); // get the input line
#endif
	if (strlen((char *)inpbuf) > linp_size)
		error("String too long");
	strcpy((char *)vp, (char *)inpbuf);
	CtoM(vp); // convert to a MMBasic string
}

void cmd_on(void)
{
	int r;
	unsigned char ss[4]; // this will be used to split up the argument line
	unsigned char *p;
	// first check if this is:   ON KEY location
	p = checkstring(cmdline, (unsigned char *)"PS2");
	if (p)
	{
		getcsargs(&p, 1);
		if (*argv[0] == '0' && !isdigit(*(argv[0] + 1)))
		{
			OnPS2GOSUB = NULL; // the program wants to turn the interrupt off
		}
		else
		{
			OnPS2GOSUB = GetIntAddress(argv[0]); // get a pointer to the interrupt routine
			IntSignal();						 // a PS2 code may already be waiting
		}
		return;
	}
	p = checkstring(cmdline, (unsigned char *)"KEY");
	if (p)
	{
		getcsargs(&p, 3);
		if (argc == 1)
		{
			if (*argv[0] == '0' && !isdigit(*(argv[0] + 1)))
			{
				OnKeyGOSUB = NULL; // the program wants to turn the interrupt off
			}
			else
			{
				OnKeyGOSUB = GetIntAddress(argv[0]); // get a pointer to the interrupt routine
				IntSignal();						 // keys may already be waiting
			}
			return;
		}
		else
		{
			keyselect = getint(argv[0], 0, 255);
			if (keyselect == 0)
			{
				KeyInterrupt = NULL; // the program wants to turn the interrupt off
			}
			else
			{
				if (*argv[2] == '0' && !isdigit(*(argv[2] + 1)))
				{
					KeyInterrupt = NULL; // the program wants to turn the interrupt off
				}
				else
				{
					if (KeyInterrupt == NULL)
						Keycomplete = false; // a key only counts while armed: one left from an earlier ON KEY or run would fire at once
					KeyInterrupt = (char *)GetIntAddress(argv[2]); // get a pointer to the interrupt routine
					IntSignal();
				}
			}
			return;
		}
	}
	p = checkstring(cmdline, (unsigned char *)"ERROR");
	if (p)
	{
		if (checkstring(p, (unsigned char *)"ABORT"))
		{
			OptionErrorSkip = 0;
			return;
		}
		MMerrno = 0; // clear the error flags
		MMerrline = 0;
		*MMErrMsg = 0;
		if (checkstring(p, (unsigned char *)"CLEAR"))
			return;
		else if (checkstring(p, (unsigned char *)"IGNORE"))
		{
			OptionErrorSkip = -1;
			return;
		}
		else if (checkstring(p, (unsigned char *)"RESTART"))
		{
			OptionErrorSkip = 999999;
			return;
		}
		else if ((p = checkstring(p, (unsigned char *)"SKIP")))
		{
			if (*p == 0 || *p == (unsigned char)'\'')
				OptionErrorSkip = 2;
			else
				OptionErrorSkip = getint(p, 1, 10000) + 1;
			ErrorSkipDepth = ExecDepth; // the count is used up at this depth (see ExecuteProgram)
			return;
		}

		SyntaxError();
		;
	}

	// if we got here the command must be the traditional:  ON nbr GOTO|GOSUB line1, line2,... etc

	ss[0] = tokenGOTO;
	ss[1] = tokenGOSUB;
	ss[2] = ',';
	ss[3] = 0;
	{													// start a new block
		getargs(&cmdline, (MAX_ARG_COUNT * 2) - 1, ss); // macro must be the first executable stmt in a block
		if (argc < 3 || !(*argv[1] == ss[0] || *argv[1] == ss[1]))
			SyntaxError();
		;
		if (argc % 2 == 0)
			SyntaxError();
		;

		r = getint(argv[0], 0, 255); // evaluate the expression controlling the statement
		if (r == 0 || r > argc / 2)
			return; // microsoft say that we just go on to the next line

		unsigned char *target; // found before anything is pushed, as in cmd_gosub: a LOCAL in it was looked for a level
							   // too deep, and one that is not there left the return stack one too high
		if (isnamestart(*argv[r * 2]))
			target = findlabel(argv[r * 2]); // must be a label
		else
			target = findline(getinteger(argv[r * 2]), true); // try for a line number

		if (*argv[1] == ss[1])
		{
			// this is a GOSUB, same as a GOTO but we need to first push the return pointer
			if (gosubindex >= GosubLimit)
				error("Too many nested GOSUB");
			errorstack[gosubindex] = CurrentLinePtr;
			substack[gosubindex] = NULL; // a GOSUB runs in the SUB it was called from
			gosubstack[gosubindex++] = nextstmt;
			g_LocalIndex++;
#ifdef SUBPROFILE
			EnterLocalFrame(); // RETURN closes a profiling frame, as for GOSUB
#endif
		}
		nextstmt = target;
	}
	//    IgnorePIN = false;
}

/**
 * @cond
 * The following section will be excluded from the documentation.
 */
// utility routine used by DoDim() below and other places in the interpreter
// checks if the type has been explicitly specified as in DIM FLOAT A, B, ... etc
// For structures, sets g_StructArg to the structure index
unsigned char *CheckIfTypeSpecified(unsigned char *p, int *type, int AllowDefaultType)
{
	unsigned char *tp;

#ifdef STRUCTENABLED
	g_StructArg = -1; // Reset struct index
#endif

	if ((tp = checkstring(p, (unsigned char *)"INTEGER")) != NULL)
		*type = T_INT | T_IMPLIED;
	else if ((tp = checkstring(p, (unsigned char *)"STRING")) != NULL)
		*type = T_STR | T_IMPLIED;
	else if ((tp = checkstring(p, (unsigned char *)"FLOAT")) != NULL)
		*type = T_NBR | T_IMPLIED;
#ifdef STRUCTENABLED
	else
	{
		// Check if it's a structure type name
		skipspace(p); // Skip any leading whitespace before type name
		int structidx = FindStructType(p);
		if (structidx >= 0)
		{
			*type = T_STRUCT | T_IMPLIED;
			g_StructArg = structidx; // Store struct index in global
			// Advance past the type name
			tp = p;
			if (issymbol(*tp))
				tp += symbolsize(*tp);
			else
				while (isnamechar(*tp))
					tp++;
			skipspace(tp);
		}
		else
		{
			if (!AllowDefaultType)
				error("Variable type");
			tp = p;
			*type = DefaultType; // if the type is not specified use the default
		}
	}
#else
	else
	{
		if (!AllowDefaultType)
			error("Variable type");
		tp = p;
		*type = DefaultType; // if the type is not specified use the default
	}
#endif
	return tp;
}

unsigned char *SetValue(unsigned char *p, int t, void *v, int maxlen)
{
	MMFLOAT f;
	long long int i64;
	unsigned char *s;
	if (t & T_STR)
	{
		p = evaluate(p, &f, &i64, &s, &t, true);
		if (*s > maxlen)
			error("String too long"); // the variable's or the member's LENGTH
		Mstrcpy(v, s);
	}
	else if (t & T_NBR)
	{
		p = evaluate(p, &f, &i64, &s, &t, false);
		if (t & T_NBR)
			(*(MMFLOAT *)v) = f;
		else
			(*(MMFLOAT *)v) = (MMFLOAT)i64;
	}
	else
	{
		p = evaluate(p, &f, &i64, &s, &t, false);
		if (t & T_INT)
			(*(long long int *)v) = i64;
		else
			(*(long long int *)v) = FloatToInt64(f);
	}
	return p;
}

// STATIC's global variable's name: a unique name from the name of the
// SUB/FUNCTION this runs in - the innermost call frame that has one (a GOSUB
// has none), so neither a call made earlier in the SUB nor an interrupt
// changes it - then 0x1E (record separator, to avoid a conflict with the
// structure member syntax), then arg, the variable's own text, as text (see
// Symbols.h).  VarName holds STATICNAMELEN bytes.  (cmd_dim, and Route
// B's compiled STATIC.)
#ifdef rp2350
#define STATICHELPER
#else
#define STATICHELPER static MIPS16 // cmd_dim's alone without Route B: optimised as it is, so that it can be inlined (flash)
#endif
STATICHELPER void StaticVarName(unsigned char *VarName, unsigned char *arg)
{
	unsigned char *def = NULL;
	int k, n, m;
	for (k = gosubindex - 1; k >= 0 && def == NULL; k--)
		def = substack[k];
	if (def == NULL)
		error("Invalid here");
	def += sizeof(CommandToken); // the name as the definition spells it, without a type suffix
	skipspace(def);
	CopyName(def, VarName, &k); // symbol or text (see Symbols.h)
	strcat((char *)VarName, "\x1e");
	n = strlen((char *)VarName);
	m = SymExpand(VarName + n, arg, strlen((char *)arg), STATICNAMELEN - 1 - n);
	if (m < 0)
		error("Variable name too long");
	VarName[n + m] = 0;
}

// STATIC's local variable: arg's name made a local (in one findvar call:
// V_DIM_NEW errors with "$ already declared" if it is taken) and pointed at
// the data of the global variable VIndexSave.  (cmd_dim, and Route B.)
STATICHELPER void StaticLink(unsigned char *arg, int typeSave, int VIndexSave)
{
	void *tv;
	int j;
#ifdef STRUCTENABLED
	if (VREC(VIndexSave)->type & T_STRUCT)
		g_StructArg = VREC(VIndexSave)->size; // (a FUNCTION called for the first values changed it)
#endif
	tv = findvar(arg, typeSave | V_LOCAL | V_FIND | V_DIM_VAR | V_DIM_NEW);
#ifdef STRUCTENABLED
	if (DimIsRealArray(RAW_DIM((*VREC(VIndexSave)), 0)) || (VREC(VIndexSave)->type & (T_STR | T_STRUCT)))
#else
	if (DimIsRealArray(RAW_DIM((*VREC(VIndexSave)), 0)) || (VREC(VIndexSave)->type & T_STR))
#endif
	{
		if (!VAR_INLINE_STR(VREC(g_VarIndex)))
			FreeMemorySafe((void **)&tv);						 // we don't need the memory allocated to the local
		VREC(g_VarIndex)->val.s = VREC(VIndexSave)->val.s; // point to the memory of the global variable
	}
	else
		VREC(g_VarIndex)->val.ia = &(VREC(VIndexSave)->val.i); // point to the data of the variable
	VREC(g_VarIndex)->type = VREC(VIndexSave)->type | T_PTR;	 // set the type to a pointer
	VREC(g_VarIndex)->size = VREC(VIndexSave)->size;			 // just in case it is a string copy the size
	for (j = 0; j < MAXDIM; j++)
		RAW_DIM((*VREC(g_VarIndex)), j) = RAW_DIM((*VREC(VIndexSave)), j); // just in case it is an array copy the dimensions
}

/** @endcond */

// A STATIC's text, name(bounds) LENGTH n, with its bounds and its length written as numbers, each worked out here, once.
// findvar reads them to see if the variable is there, again to make it, and a third time for its local, and a FUNCTION in
// them was called each time. It is the text itself when they are numbers already or there are none. What findvar has an
// error for is left as it is for findvar. type is the declaration's: only a string has a LENGTH.
static unsigned char *MIPS16 DimNumbers(unsigned char *arg, int type)
{
	unsigned char *p = arg, *q, *out, *o, c = '(';
	int n = 0;
	skipspace(p);
	if (issymbol(*p))
		p += symbolsize(*p); // the name: a symbol (Symbols.h), or text
	else
		while (isnamechar(*p))
			p++;
	if (*p == '$')
	{
		type = T_STR;
		p++;
	}
	else if (*p == '%' || *p == '!')
	{
		type = T_INT;
		p++;
	}
	q = p; // numbers already?
	if (*q == '(')
	{
		do
			q++;
		while (isdigit(*q) || *q == ' ' || *q == ',');
		if (*q == ')')
			q++;
		else
			q = NULL;
	}
	if (q != NULL)
	{
		skipspace(q);
		if (*q == 0 || !(type & T_STR) || (q = checkstring(q, (unsigned char *)"LENGTH")) == NULL)
			return arg;
		while (isdigit(*q))
			q++;
		if (*q == 0)
			return arg;
	}
	out = GetTempMemory(STRINGSIZE * 2); // (the text, and at most MAXDIM + 1 numbers more)
	memcpy(out, arg, p - arg);
	o = out + (p - arg);
	if (*p == '(')
	{
		do
		{
			MMFLOAT f;
			long long int v;
			unsigned char *s;
			int t = T_NOTYPE;
			p++;
			skipspace(p);
			if (n++ == MAXDIM || *p == ',' || *p == ')')
				return arg;
			p = evaluate(p, &f, &v, &s, &t, false);
			if (t & T_STR)
				return arg;
			if (t & T_NBR)
				v = FloatToInt32(f);
			if (v < 0)
				return arg; // (nor is a minus sign as text an operator)
			*o++ = c;
			c = ',';
			IntToStr((char *)o, v, 10);
			o += strlen((char *)o);
			skipspace(p);
		} while (*p == ',');
		if (*p != ')')
			return arg;
		p++;
		*o++ = ')';
	}
	skipspace(p);
	if ((type & T_STR) && (q = checkstring(p, (unsigned char *)"LENGTH")) != NULL)
	{
		strcpy((char *)o, " LENGTH ");
		IntToStr((char *)o + strlen((char *)o), getint(q, 1, MAXSTRLEN), 10);
	}
	else
	{
		if (*p)
			*o++ = ' ';
		strcpy((char *)o, (char *)p);
	}
	return out;
}

// In a declaration, the next AS, = or comment from p, or the end: past a LENGTH, but not inside its expression's brackets
// or strings (a comparison is '=', a string may hold a ' - issue #104)
static unsigned char *MIPS16 DimWord(unsigned char *p)
{
	for (int depth = 0; *p && !(depth == 0 && (*p == tokenAS || *p == (unsigned char)'\'' || *p == tokenEQUAL)); p++)
	{
		if (*p == '"')
		{
			while (p[1] && p[1] != '"')
				p++;
			if (p[1])
				p++; // to the closing quote
		}
		else if (*p == '(' || (tokentype(*p) & T_FUN))
			depth++;
		else if (*p == ')')
			depth--;
	}
	return p;
}

// define a variable
// DIM [AS INTEGER|FLOAT|STRING] var[(d1 [,d2,...]] [AS INTEGER|FLOAT|STRING] [, ..., ...]
// LOCAL also uses this function the routines only differ in that LOCAL can only be used in a sub/fun
void MIPS16 cmd_dim(void)
{
	int i, j, k, type, typeSave, ImpliedType = 0, VIndexSave, StaticVar = false;
	unsigned char *p, chSave, *chPosit;
	unsigned char VarName[STATICNAMELEN];
	unsigned char *vn;
	void *v;
#ifdef STRUCTENABLED
	int ImpliedStruct, StructArg; // (g_StructArg for the names, and for this one: a call of a FUNCTION changes it)
#endif

	if (*cmdline == tokenAS)
		cmdline++;									// this means that we can use DIM AS INTEGER a, b, etc
	p = CheckIfTypeSpecified(cmdline, &type, true); // check for DIM FLOAT A, B, ...
	ImpliedType = type;
#ifdef STRUCTENABLED
	ImpliedStruct = g_StructArg;
#endif
	{ //  macro must be the first executable stmt in a block
		getcsargs(&p, (MAX_ARG_COUNT * 2) - 1);
		if ((argc & 0x01) == 0)
			SyntaxError();
		;

		for (i = 0; i < argc; i += 2)
		{
			type = ImpliedType;			 // each name has the type before the names, or its own AS type (set back
										 // only after making a variable, a STATIC whose global existed kept the one before)
#ifdef STRUCTENABLED
			StructArg = ImpliedStruct;
#endif
			p = DimWord(skipvar(argv[i], false)); // point to after the variable, and any LENGTH: to an "AS" or an "="
			chSave = *p;
			chPosit = p;
			*p = 0; // save the char then terminate the string so that LENGTH is evaluated correctly
			if (chSave == tokenAS)
			{ // are we using Microsoft syntax (eg, AS INTEGER)?
				if (ImpliedType & T_IMPLIED)
					error("Type specified twice");
				p++;									  // step over the AS token
				skipspace(p);							  // skip any whitespace after AS
				p = CheckIfTypeSpecified(p, &type, true); // and get the type
				if (!(type & T_IMPLIED))
					error("Variable type");
#ifdef STRUCTENABLED
				StructArg = g_StructArg;
#endif
				skipspace(p);
				if ((type & T_STR) && checkstring(p, (unsigned char *)"LENGTH"))
				{ // AS STRING LENGTH n, as in a TYPE: findvar reads the length after the name (it was passed over in silence)
					unsigned char *to = DimWord(p);
					int l = strlen((char *)argv[i]);
					vn = GetTempMemory(l + 1 + (to - p) + 1);
					memcpy(vn, argv[i], l);
					vn[l] = ' ';
					memcpy(vn + l + 1, p, to - p);
					argv[i] = vn;
					p = to;
				}
			}

			if (cmdtoken == cmdLOCAL)
			{
				if (g_LocalIndex == 0)
					error("Invalid here");
				type |= V_LOCAL; // local if defined in a sub/fun
			}

#ifdef STRUCTENABLED
			if (type & T_STRUCT)
				argv[i] = DimNumbers(argv[i], type); // (findvar must not call a FUNCTION for the bounds)
#endif
			if (cmdtoken == cmdSTATIC)
			{
				if (g_LocalIndex == 0)
					error("Invalid here");
				argv[i] = DimNumbers(argv[i], type); // (worked out once)
				StaticVarName(VarName, argv[i]);
				StaticVar = NAMELEN_STATIC;				  // flag for marking the variable as static
			}
			vn = StaticVar ? VarName : argv[i]; // (it was copied into VarName, unchecked)
#ifdef STRUCTENABLED
			g_StructArg = StructArg;
#endif

			typeSave = type;
			if (StaticVar)
			{
				// STATIC: the global mangled-name backing variable may be
				// reused across calls, so we must NOT raise "$ already
				// declared".  Use the historical two-step: probe first, then
				// create only if missing.
				v = findvar(vn, type | V_NOFIND_NULL);
				VIndexSave = g_VarIndex;
			}
			else
			{
				// Plain DIM / LOCAL: collapse the legacy "check then create"
				// pair into a single findvar() call by passing V_DIM_NEW,
				// which makes findvar emit "$ already declared" itself if
				// the name is taken.
				v = NULL;
				VIndexSave = -1;
			}
			if (v == NULL)
			{																 // not found (or not yet looked up for non-STATIC case)
				v = findvar(vn, type | V_FIND | V_DIM_VAR | V_DIM_NEW);		 // create the variable
				type = TypeMask(VREC(g_VarIndex)->type);
				VIndexSave = g_VarIndex;
				// Mark static variables with NAMELEN_STATIC so struct member lookup skips them
				if (StaticVar)
					VREC(VIndexSave)->namelen |= NAMELEN_STATIC;
				*chPosit = chSave; // restore the char previously removed
				if (DimIsEmptyParam(RAW_DIM((*VREC(g_VarIndex)), 0)))
					error("Array dimensions");
				if (DimIsRealArray(RAW_DIM((*VREC(g_VarIndex)), 0)))
				{
					g_DimUsed = true; // prevent OPTION BASE from being used
					v = VREC(g_VarIndex)->val.s;
				}
				while (*p && *p != '\'' && tokenfunction(*p) != op_equal)
					p++; // search through the line looking for the equals sign
				if (tokenfunction(*p) == op_equal)
				{
					p++; // step over the equals sign
					skipspace(p);
#ifdef STRUCTENABLED
					// Handle struct initialization: DIM var AS StructType = (val1, val2, ...)
					if (VREC(g_VarIndex)->type & T_STRUCT)
					{
						if (*p != '(')
							error("Expected '(' for structure initialisation");

						int struct_idx = (int)VREC(VIndexSave)->size;
						struct s_structdef *sd = g_structtbl[struct_idx];
						int struct_size = sd->total_size;
						unsigned char *struct_ptr = (unsigned char *)v;

						// Calculate number of struct elements (1 for simple, more for array)
						int num_elements = 1;
						if (DimIsRealArray(RAW_DIM((*VREC(VIndexSave)), 0)))
						{
							for (j = 1, k = 0; k < MAXDIM && !DimIsEnd(RAW_DIM((*VREC(VIndexSave)), k)); k++)
							{
								num_elements *= DimElements(RAW_DIM((*VREC(VIndexSave)), k));
							}
						}

						p++; // step over opening '('
						skipspace(p);

						// Process each struct element
						for (int elem = 0; elem < num_elements; elem++)
						{
							// Process each member of the struct
							for (int m = 0; m < sd->num_members; m++)
							{
								struct s_structmember *member = &sd->members[m];
								unsigned char *member_ptr = struct_ptr + member->offset;

								// Calculate number of array elements for this member (1 if not array)
								int member_elements = 1;
								if (DimIsAllocated(RAW_DIM(*member, 0)))
								{
									for (k = 0; k < MAXDIM && !DimIsEnd(RAW_DIM(*member, k)); k++)
									{
										member_elements *= DimElements(RAW_DIM(*member, k));
									}
								}

								// Process each element of member array (or just 1 if not array)
								for (int me = 0; me < member_elements; me++)
								{
									skipspace(p);
									if (*p == ')' || *p == 0)
										error("Not enough initialisation values");

									// Determine member size for pointer advancement
									int elem_size = 0;
									if (member->type & T_STR)
										elem_size = member->size + 1;
									else if (member->type & T_NBR)
										elem_size = sizeof(MMFLOAT);
									else if (member->type & T_INT)
										elem_size = sizeof(long long int);
									else
										error("Unsupported member type in initialisation");

									// Use SetValue to parse and assign the value
									p = SetValue(p, member->type, member_ptr, member->size);
									member_ptr += elem_size;

									skipspace(p);
									// Check for comma (more values) or closing paren
									if (*p == ',')
									{
										p++; // skip comma
									}
									else if (*p != ')')
									{
										error("Expected ',' or ')' in structure initialisation");
									}
								}
							}
							// Move to next struct element in array
							struct_ptr += struct_size;
						}

						skipspace(p);
						if (*p != ')')
							error("Expected ')' at end of structure initialisation");
					}
					else
#endif
						if (DimIsRealArray(RAW_DIM((*VREC(g_VarIndex)), 0)) && *p == '(')
					{
						// calculate the overall size of the array
						for (j = 1, k = 0; k < MAXDIM && !DimIsEnd(RAW_DIM((*VREC(VIndexSave)), k)); k++)
						{
							j *= DimElements(RAW_DIM((*VREC(VIndexSave)), k));
						}
						do
						{
							p++; // step over the opening bracket or terminating comma
							p = SetValue(p, type, v, VREC(VIndexSave)->size);
							if (type & T_STR)
								v = (char *)v + VREC(VIndexSave)->size + 1;
							if (type & T_NBR)
								v = (char *)v + sizeof(MMFLOAT);
							if (type & T_INT)
								v = (char *)v + sizeof(long long int);
							skipspace(p);
							j--;
						} while (j > 0 && *p == ',');
						if (*p != ')')
							error("Number of initialising values");
						if (j != 0)
							error("Number of initialising values");
					}
					else
						SetValue(p, type, v, VREC(VIndexSave)->size);
				}
				type = ImpliedType;
			}
			else
			{
				if (!StaticVar)
					error("$ already declared", vn);
			}

			// if it is a STATIC var create a local var pointing to the global var
			if (StaticVar)
			{
				*chPosit = 0; // the name's text alone again, as for the global: with the = put back, findvar
							  // read LENGTH n = value as one expression ("Incompatible types")
				StaticLink(argv[i], typeSave, VIndexSave);
			}
		}
	}
}

void MIPS16 cmd_const(void)
{
	unsigned char *p;
	void *v;
	int i, type;

	getcsargs(&cmdline, (MAX_ARG_COUNT * 2) - 1); //  macro must be the first executable stmt in a block
	if ((argc & 0x01) == 0)
		SyntaxError();
	;

	for (i = 0; i < argc; i += 2)
	{
		p = skipvar(argv[i], false); // point to after the variable
		skipspace(p);
		if (tokenfunction(*p) != op_equal)
			SyntaxError();
		;	 // must be followed by an equals sign
		p++; // step over the equals sign
		type = T_NOTYPE;
		v = DoExpression(p, &type); // evaluate the constant's value
		type = TypeMask(type);
		type |= V_FIND | V_DIM_VAR | T_CONST | T_IMPLIED;
		if (g_LocalIndex != 0)
			type |= V_LOCAL;	// local if defined in a sub/fun
		findvar(argv[i], type); // create the variable
		if (DimIsAllocated(RAW_DIM((*VREC(g_VarIndex)), 0)))
			error("Invalid constant");
		if (TypeMask(VREC(g_VarIndex)->type) != TypeMask(type))
			error("Invalid constant");
		else
		{
			if (type & T_NBR)
				VREC(g_VarIndex)->val.f = *(MMFLOAT *)v; // and set its value
			if (type & T_INT)
				VREC(g_VarIndex)->val.i = *(long long int *)v;
			if (type & T_STR)
			{
				if ((unsigned char)*(unsigned char *)v < (MAXDIM - 1) * sizeof(RAW_DIM((*VREC(g_VarIndex)), 1)))
				{
					if (!VAR_INLINE_STR(VREC(g_VarIndex)))
						FreeMemorySafe((void **)&VREC(g_VarIndex)->val.s);
					VREC(g_VarIndex)->val.s = (void *)&RAW_DIM((*VREC(g_VarIndex)), 1);
				}
				Mstrcpy((unsigned char *)VREC(g_VarIndex)->val.s, (unsigned char *)v);
			}
		}
	}
}

#ifdef STRUCTENABLED
// TYPE typename - At runtime, just skip to END TYPE (like SUB/FUN)
// Structure definition is processed in PrepareProgramExt
#ifdef rp2350
void cmd_type(void)
#else
void MIPS16 cmd_type(void)
#endif
{
	unsigned char *p;

	// At runtime, we just skip past the TYPE block
	// The structure definition was already built during PrepareProgram
	p = nextstmt;
	while (1)
	{
		p = GetNextCommand(p, NULL, (unsigned char *)"No matching END TYPE");
		CommandToken tkn = commandtbl_at(p);
		if (tkn == cmdTYPE)
			error("Nested TYPE not allowed");
		if (tkn == cmdEND_TYPE)
		{
			skipelement(p);
			nextstmt = p;
			break;
		}
	}
}

// END TYPE - should never be executed directly (only reached via cmd_type skip)
#ifdef rp2350
void cmd_endtype(void)
#else
void MIPS16 cmd_endtype(void)
#endif
{
	error("END TYPE without TYPE");
}

// STRUCT command - operations on structure variables
// Syntax:
//   STRUCT COPY source TO destination
//   STRUCT COPY source() TO destination()  - copy entire array
//   (future: STRUCT PRINT var, STRUCT CLEAR var, etc.)
#ifdef rp2350
void cmd_struct(void)
#else
void MIPS16 cmd_struct(void)
#endif
{
	unsigned char *p;

	if ((p = checkstring(cmdline, (unsigned char *)"COPY")) != NULL)
	{
		// STRUCT COPY source TO destination
		// STRUCT COPY source() TO destination()  - copy entire array
		unsigned char *src_ptr, *dst_ptr;
		int src_idx, dst_idx, src_struct_type, dst_struct_type;
		unsigned char *tp;
		int src_is_array = 0, dst_is_array = 0;
		int src_num_elements = 1, dst_num_elements = 1;

		skipspace(p);

		// Get source variable - V_EMPTY_OK allows empty () for arrays
		src_ptr = findvar(p, V_FIND | V_NOFIND_ERR | V_EMPTY_OK);
		src_idx = g_VarIndex;

		// Check source is a struct (not a member access)
		if (!(VREC(src_idx)->type & T_STRUCT))
			error("Source must be a structure variable");

		// For struct arrays, the pointer returned is to the specific element
		// but we need to verify this is a whole struct, not a member
		if (g_StructMemberType != 0)
			error("Cannot copy structure member, use whole structure");

		src_struct_type = (int)VREC(src_idx)->size; // struct type index stored in size field

		// Check if source is an array with empty parentheses (whole array copy)
		// V_EMPTY_OK returns base pointer when () is empty
		if (DimIsAllocated(RAW_DIM((*VREC(src_idx)), 0)))
		{
			// It's an array - check if empty parentheses were used
			unsigned char *paren = (unsigned char *)strchr((char *)p, '(');
			if (paren)
			{
				paren++;
				skipspace(paren);
				if (*paren == ')')
				{
					// Empty parentheses - whole array copy
					src_is_array = 1;
					for (int d = 0; d < MAXDIM && !DimIsEnd(RAW_DIM((*VREC(src_idx)), d)); d++)
					{
						src_num_elements *= DimElements(RAW_DIM((*VREC(src_idx)), d));
					}
				}
			}
		}

		// Skip past the source variable to find TO
		tp = skipvar(p, false);
		skipspace(tp);

		// Check for TO keyword (tokenized)
		if (*tp != tokenTO)
			error("Expected TO");
		tp++; // skip TO token
		skipspace(tp);

		// Get destination variable
		dst_ptr = findvar(tp, V_FIND | V_NOFIND_ERR | V_EMPTY_OK);
		dst_idx = g_VarIndex;

		// Check destination is a struct
		if (!(VREC(dst_idx)->type & T_STRUCT))
			error("Destination must be a structure variable");

		if (g_StructMemberType != 0)
			error("Cannot copy to structure member, use whole structure");

		dst_struct_type = (int)VREC(dst_idx)->size;

		// Check if destination is an array with empty parentheses
		if (DimIsAllocated(RAW_DIM((*VREC(dst_idx)), 0)))
		{
			unsigned char *paren = (unsigned char *)strchr((char *)tp, '(');
			if (paren)
			{
				paren++;
				skipspace(paren);
				if (*paren == ')')
				{
					dst_is_array = 1;
					for (int d = 0; d < MAXDIM && !DimIsEnd(RAW_DIM((*VREC(dst_idx)), d)); d++)
					{
						dst_num_elements *= DimElements(RAW_DIM((*VREC(dst_idx)), d));
					}
				}
			}
		}

		// Validate same struct type
		if (src_struct_type != dst_struct_type)
			error("Structure types must match");

		// Validate array copy consistency
		if (src_is_array != dst_is_array)
			error("Both source and destination must be arrays or both must be single structs");

		// For array copy, destination must be at least as large as source
		if (src_is_array && dst_num_elements < src_num_elements)
			error("Destination array too small");

		// Perform the copy
		int struct_size = g_structtbl[src_struct_type]->total_size;
		int copy_size = struct_size * src_num_elements;
		memcpy(dst_ptr, src_ptr, copy_size);
	}
	else if ((p = checkstring(cmdline, (unsigned char *)"SORT")) != NULL)
	{
		// STRUCT SORT array().membername [, flags]
		// flags: bit0=reverse, bit1=case insensitive (strings), bit2=empty strings at end (strings)
		int arr_idx, struct_type;
		unsigned char *tp;
		int flags = 0;
		int member_type, member_offset, member_size;
		int num_elements;
		int struct_size;

		skipspace(p);

		// Get array variable with member access: array().membername
		// findvar will resolve the member access and set g_StructMemberType/Offset/Size
		findvar(p, V_FIND | V_NOFIND_ERR | V_EMPTY_OK);
		arr_idx = g_VarIndex;

		// Check it's a struct array with member access
		if (!(VREC(arr_idx)->type & T_STRUCT))
			error("Expected a structure array");
		if (DimIsScalar(RAW_DIM((*VREC(arr_idx)), 0)))
			error("Expected a structure array");
		if (g_StructMemberType == 0)
			error("Expected structarray().membername syntax");

		// Get member info from globals set by findvar
		member_type = g_StructMemberType;
		member_offset = g_StructMemberOffset;
		member_size = g_StructMemberSize;
		(void)member_size; // Used for validation, suppress unused warning

		// Member cannot be a nested struct
		if (member_type == T_STRUCT)
			error("Cannot sort by nested structure member");

		struct_type = (int)VREC(arr_idx)->size;
		struct_size = g_structtbl[struct_type]->total_size;

		// Calculate number of elements
		num_elements = 1;
		for (int d = 0; d < MAXDIM && !DimIsEnd(RAW_DIM((*VREC(arr_idx)), d)); d++)
		{
			num_elements *= DimElements(RAW_DIM((*VREC(arr_idx)), d));
		}

		// Skip past array().membername to find optional flags
		tp = skipvar(p, false);
		skipspace(tp);

		// Check for optional flags parameter
		if (*tp == ',')
		{
			tp++;
			skipspace(tp);
			flags = (int)getint(tp, 0, 7);
		}

		// Get pointer to array data
		unsigned char *base_ptr = VREC(arr_idx)->val.s;

		// Allocate temporary buffer for swap
		unsigned char *temp = GetTempMemory(struct_size);

		// Shell sort implementation (efficient for medium arrays, in-place)
		int gap, i, j;
		int reverse = flags & 1;
		int case_insensitive = flags & 2;
		int empty_at_end = flags & 4;

		for (gap = num_elements / 2; gap > 0; gap /= 2)
		{
			for (i = gap; i < num_elements; i++)
			{
				memcpy(temp, base_ptr + i * struct_size, struct_size);

				for (j = i; j >= gap; j -= gap)
				{
					unsigned char *elem_j_gap = base_ptr + (j - gap) * struct_size;
					unsigned char *val_a = elem_j_gap + member_offset;
					unsigned char *val_b = temp + member_offset;
					int cmp = 0;

					// Compare based on member type
					if (member_type & T_INT)
					{
						long long int a = *(long long int *)val_a;
						long long int b = *(long long int *)val_b;
						if (a < b)
							cmp = -1;
						else if (a > b)
							cmp = 1;
						else
							cmp = 0;
					}
					else if (member_type & T_NBR)
					{
						MMFLOAT a = *(MMFLOAT *)val_a;
						MMFLOAT b = *(MMFLOAT *)val_b;
						if (a < b)
							cmp = -1;
						else if (a > b)
							cmp = 1;
						else
							cmp = 0;
					}
					else if (member_type & T_STR)
					{
						// MMBasic strings: first byte is length
						int len_a = *val_a;
						int len_b = *val_b;

						// Handle empty strings at end option
						if (empty_at_end)
						{
							if (len_a == 0 && len_b != 0)
							{
								cmp = 1; // Empty string a goes after b
							}
							else if (len_a != 0 && len_b == 0)
							{
								cmp = -1; // Non-empty a goes before empty b
							}
							else if (len_a == 0 && len_b == 0)
							{
								cmp = 0; // Both empty, equal
							}
							else
							{
								// Both non-empty, compare normally
								int minlen = (len_a < len_b) ? len_a : len_b;
								if (case_insensitive)
								{
									for (int k = 1; k <= minlen; k++)
									{
										int ca = toupper(val_a[k]);
										int cb = toupper(val_b[k]);
										if (ca < cb)
										{
											cmp = -1;
											break;
										}
										if (ca > cb)
										{
											cmp = 1;
											break;
										}
									}
								}
								else
								{
									for (int k = 1; k <= minlen; k++)
									{
										if (val_a[k] < val_b[k])
										{
											cmp = -1;
											break;
										}
										if (val_a[k] > val_b[k])
										{
											cmp = 1;
											break;
										}
									}
								}
								if (cmp == 0)
								{
									if (len_a < len_b)
										cmp = -1;
									else if (len_a > len_b)
										cmp = 1;
								}
							}
						}
						else
						{
							// Normal string comparison
							int minlen = (len_a < len_b) ? len_a : len_b;
							if (case_insensitive)
							{
								for (int k = 1; k <= minlen; k++)
								{
									int ca = toupper(val_a[k]);
									int cb = toupper(val_b[k]);
									if (ca < cb)
									{
										cmp = -1;
										break;
									}
									if (ca > cb)
									{
										cmp = 1;
										break;
									}
								}
							}
							else
							{
								for (int k = 1; k <= minlen; k++)
								{
									if (val_a[k] < val_b[k])
									{
										cmp = -1;
										break;
									}
									if (val_a[k] > val_b[k])
									{
										cmp = 1;
										break;
									}
								}
							}
							if (cmp == 0)
							{
								if (len_a < len_b)
									cmp = -1;
								else if (len_a > len_b)
									cmp = 1;
							}
						}
					}

					// Apply reverse flag
					if (reverse)
						cmp = -cmp;

					// If elem[j-gap] > temp, shift it up
					if (cmp > 0)
					{
						memcpy(base_ptr + j * struct_size, elem_j_gap, struct_size);
					}
					else
					{
						break;
					}
				}
				memcpy(base_ptr + j * struct_size, temp, struct_size);
			}
		}
	}
	else if ((p = checkstring(cmdline, (unsigned char *)"CLEAR")) != NULL)
	{
		// STRUCT CLEAR var or STRUCT CLEAR array()
		// Resets all members to defaults (0 for numbers, "" for strings)
		int var_idx, struct_type;
		unsigned char *var_ptr;
		int struct_size;

		skipspace(p);

		// Get variable - V_EMPTY_OK allows empty () for arrays
		var_ptr = findvar(p, V_FIND | V_NOFIND_ERR | V_EMPTY_OK);
		var_idx = g_VarIndex;

		// Check it's a struct
		if (!(VREC(var_idx)->type & T_STRUCT))
			error("Expected a structure variable");

		if (g_StructMemberType != 0)
			error("Cannot clear a structure member, use whole structure");

		struct_type = (int)VREC(var_idx)->size;
		struct_size = g_structtbl[struct_type]->total_size;

		// Calculate total size if array
		int num_elements = 1;
		if (DimIsAllocated(RAW_DIM((*VREC(var_idx)), 0)))
		{
			for (int d = 0; d < MAXDIM && !DimIsEnd(RAW_DIM((*VREC(var_idx)), d)); d++)
			{
				num_elements *= DimElements(RAW_DIM((*VREC(var_idx)), d));
			}
		}

		// Zero the memory
		memset(var_ptr, 0, struct_size * num_elements);
	}
	else if ((p = checkstring(cmdline, (unsigned char *)"SWAP")) != NULL)
	{
		// STRUCT SWAP var1, var2
		// Swaps two struct variables (must be same type)
		unsigned char *src_ptr, *dst_ptr;
		int src_idx, dst_idx;
		int src_struct_type, dst_struct_type;
		unsigned char *tp;

		skipspace(p);

		// Get first variable
		src_ptr = findvar(p, V_FIND | V_NOFIND_ERR);
		src_idx = g_VarIndex;

		if (!(VREC(src_idx)->type & T_STRUCT))
			error("First argument must be a structure variable");

		if (g_StructMemberType != 0)
			error("Cannot swap structure member, use whole structure");

		src_struct_type = (int)VREC(src_idx)->size;

		// Skip past first variable to find comma
		tp = skipvar(p, false);
		skipspace(tp);

		if (*tp != ',')
			error("Expected comma");
		tp++;
		skipspace(tp);

		// Get second variable
		dst_ptr = findvar(tp, V_FIND | V_NOFIND_ERR);
		dst_idx = g_VarIndex;

		if (!(VREC(dst_idx)->type & T_STRUCT))
			error("Second argument must be a structure variable");

		if (g_StructMemberType != 0)
			error("Cannot swap structure member, use whole structure");

		dst_struct_type = (int)VREC(dst_idx)->size;

		// Validate same struct type
		if (src_struct_type != dst_struct_type)
			error("Structure types must match");

		// Perform the swap using temp memory
		int swap_size = g_structtbl[src_struct_type]->total_size;
		unsigned char *temp = GetTempMemory(swap_size);
		memcpy(temp, src_ptr, swap_size);
		memcpy(src_ptr, dst_ptr, swap_size);
		memcpy(dst_ptr, temp, swap_size);
	}
	else if ((p = checkstring(cmdline, (unsigned char *)"SAVE")) != NULL)
	{
		// STRUCT SAVE #n, var or STRUCT SAVE #n, array() or STRUCT SAVE #n, array(i)
		// Writes struct data as binary to open file
		int fnbr;
		int var_idx, struct_type, struct_size;
		unsigned char *var_ptr;

		skipspace(p);

		// Get file number
		if (*p != '#')
			error("Expected #filenumber");
		p++;
		fnbr = getinteger(p);

		// Validate file number and that it's a disk file
		if (fnbr < 1 || fnbr > MAXOPENFILES)
			error("Invalid file number");
		if (FileTable[fnbr].com == 0)
			error("File not open");
		if (FileTable[fnbr].com <= MAXCOMPORTS)
			error("Not a disk file");

		// Skip past file number to comma (over its brackets and strings: issue #106)
		p = skipexpression(p);
		if (*p != ',')
			error("Expected comma");
		p++;
		skipspace(p);

		// Save pointer to variable name for parenthesis check
		unsigned char *varname = p;

		// Get variable - V_EMPTY_OK allows empty () for arrays
		var_ptr = findvar(p, V_FIND | V_NOFIND_ERR | V_EMPTY_OK);
		var_idx = g_VarIndex;

		if (!(VREC(var_idx)->type & T_STRUCT))
			error("Expected a structure variable");

		if (g_StructMemberType != 0)
			error("Cannot save a structure member, use whole structure");

		struct_type = (int)VREC(var_idx)->size;
		struct_size = g_structtbl[struct_type]->total_size;

		// Determine if it's an array and how to handle it
		int num_elements = 1;
		int is_array = DimIsAllocated(RAW_DIM((*VREC(var_idx)), 0));

		if (is_array)
		{
			// Check for parentheses
			unsigned char *paren = (unsigned char *)strchr((char *)varname, '(');
			if (!paren)
				error("Array variable requires () or (index)");

			paren++;
			skipspace(paren);
			if (*paren == ')')
			{
				// Empty brackets - save entire array
				for (int d = 0; d < MAXDIM && !DimIsEnd(RAW_DIM((*VREC(var_idx)), d)); d++)
				{
					num_elements *= DimElements(RAW_DIM((*VREC(var_idx)), d));
				}
			}
			else
			{
				// Has index - findvar already resolved to the correct element
				// var_ptr points to the specific element, save just one
				num_elements = 1;
			}
		}

		// Write struct data to file
		FilePutData((char *)var_ptr, fnbr, struct_size * num_elements);
	}
	else if ((p = checkstring(cmdline, (unsigned char *)"LOAD")) != NULL)
	{
		// STRUCT LOAD #n, var or STRUCT LOAD #n, array() or STRUCT LOAD #n, array(i)
		// Reads struct data as binary from open file
		int fnbr;
		int var_idx, struct_type, struct_size;
		unsigned char *var_ptr;
		unsigned int bytes_read;

		skipspace(p);

		// Get file number
		if (*p != '#')
			error("Expected #filenumber");
		p++;
		fnbr = getinteger(p);

		// Validate file number and that it's a disk file
		if (fnbr < 1 || fnbr > MAXOPENFILES)
			error("Invalid file number");
		if (FileTable[fnbr].com == 0)
			error("File not open");
		if (FileTable[fnbr].com <= MAXCOMPORTS)
			error("Not a disk file");

		// Skip past file number to comma (over its brackets and strings: issue #106)
		p = skipexpression(p);
		if (*p != ',')
			error("Expected comma");
		p++;
		skipspace(p);

		// Save pointer to variable name for parenthesis check
		unsigned char *varname = p;

		// Get variable - V_EMPTY_OK allows empty () for arrays
		var_ptr = findvar(p, V_FIND | V_NOFIND_ERR | V_EMPTY_OK);
		var_idx = g_VarIndex;

		if (!(VREC(var_idx)->type & T_STRUCT))
			error("Expected a structure variable");

		if (g_StructMemberType != 0)
			error("Cannot load into a structure member, use whole structure");

		struct_type = (int)VREC(var_idx)->size;
		struct_size = g_structtbl[struct_type]->total_size;

		// Determine if it's an array and how to handle it
		int num_elements = 1;
		int is_array = DimIsAllocated(RAW_DIM((*VREC(var_idx)), 0));

		if (is_array)
		{
			// Check for parentheses
			unsigned char *paren = (unsigned char *)strchr((char *)varname, '(');
			if (!paren)
				error("Array variable requires () or (index)");

			paren++;
			skipspace(paren);
			if (*paren == ')')
			{
				// Empty brackets - load entire array
				for (int d = 0; d < MAXDIM && !DimIsEnd(RAW_DIM((*VREC(var_idx)), d)); d++)
				{
					num_elements *= DimElements(RAW_DIM((*VREC(var_idx)), d));
				}
			}
			else
			{
				// Has index - findvar already resolved to the correct element
				// var_ptr points to the specific element, load just one
				num_elements = 1;
			}
		}

		// Read struct data from file
		FileGetData(fnbr, var_ptr, struct_size * num_elements, &bytes_read);
		if (bytes_read != struct_size * num_elements)
			error("Not enough data in the file");
	}
	else if ((p = checkstring(cmdline, (unsigned char *)"PRINT")) != NULL)
	{
		// STRUCT PRINT var or STRUCT PRINT array() or STRUCT PRINT array(n)
		// Prints all members of a structure for debugging
		int var_idx, struct_type, struct_size;
		unsigned char *var_ptr;
		struct s_structdef *sd;

		skipspace(p);

		// Get variable - V_EMPTY_OK allows empty () for arrays
		var_ptr = findvar(p, V_FIND | V_NOFIND_ERR | V_EMPTY_OK);
		var_idx = g_VarIndex;

		if (!(VREC(var_idx)->type & T_STRUCT))
			error("Expected a structure variable");

		if (g_StructMemberType != 0)
			error("Cannot print a structure member, use whole structure");

		struct_type = (int)VREC(var_idx)->size;
		struct_size = g_structtbl[struct_type]->total_size;
		sd = g_structtbl[struct_type];

		// Calculate number of elements to print
		int num_elements = 1;
		int is_array = DimIsAllocated(RAW_DIM((*VREC(var_idx)), 0));
		int single_element = 0;

		// Check if this is an indexed array access (e.g., arr(2)) vs whole array (arr())
		// If findvar resolved to a specific element, var_ptr points to that element
		// We detect this by checking if parentheses contain a value
		unsigned char *paren = (unsigned char *)strchr((char *)p, '(');
		if (paren && is_array)
		{
			paren++;
			skipspace(paren);
			if (*paren != ')')
			{
				// Has an index - print single element
				single_element = 1;
				num_elements = 1;
			}
		}

		if (is_array && !single_element)
		{
			for (int d = 0; d < MAXDIM && !DimIsEnd(RAW_DIM((*VREC(var_idx)), d)); d++)
			{
				num_elements *= DimElements(RAW_DIM((*VREC(var_idx)), d));
			}
		}

		// Print structure type name
		MMPrintString((char *)sd->name);
		if (is_array && !single_element)
		{
			char buf[32];
			sprintf(buf, " array (%d elements):\r\n", num_elements);
			MMPrintString(buf);
		}
		else if (single_element)
		{
			MMPrintString(":\r\n");
		}
		else
		{
			MMPrintString(":\r\n");
		}

		// Print each element
		for (int elem = 0; elem < num_elements; elem++)
		{
			unsigned char *elem_ptr = var_ptr + (elem * struct_size);

			if (is_array && !single_element)
			{
				char buf[32];
				sprintf(buf, "[%d]:\r\n", elem + g_OptionBase);
				MMPrintString(buf);
			}

			// Print each member
			for (int m = 0; m < sd->num_members; m++)
			{
				struct s_structmember *sm = &sd->members[m];
				unsigned char *member_ptr = elem_ptr + sm->offset;
				char buf[STRINGSIZE];

				// Calculate array elements for this member
				int member_elements = 1;
				for (int d = 0; d < MAXDIM && !DimIsEnd(RAW_DIM(*sm, d)); d++)
				{
					member_elements *= DimElements(RAW_DIM(*sm, d));
				}

				if (sm->type == T_STRUCT)
				{
					// Nested structure - print recursively with indentation
					struct s_structdef *nested_sd = g_structtbl[sm->size];
					sprintf(buf, "  .%s = %s:\r\n", sm->name, nested_sd->name);
					MMPrintString(buf);

					// Print nested members with extra indent
					for (int nm = 0; nm < nested_sd->num_members; nm++)
					{
						struct s_structmember *nsm = &nested_sd->members[nm];
						unsigned char *nested_ptr = member_ptr + nsm->offset;

						sprintf(buf, "    .%s = ", nsm->name);
						MMPrintString(buf);

						if (nsm->type == T_INT)
						{
							long long int val = *(long long int *)nested_ptr;
							sprintf(buf, "%lld", val);
							MMPrintString(buf);
						}
						else if (nsm->type == T_NBR)
						{
							MMFLOAT val = *(MMFLOAT *)nested_ptr;
							FloatToStr(buf, val, 0, STR_AUTO_PRECISION, ' '); // pico printf %g is broken; use MMBasic's formatter
							MMPrintString(buf);								  // FloatToStr emits '-' for negatives and no leading char for positives
						}
						else if (nsm->type == T_STR)
						{
							MMPrintString("\"");
							int len = *nested_ptr;
							for (int c = 0; c < len; c++)
							{
								char ch[2] = {nested_ptr[c + 1], 0};
								MMPrintString(ch);
							}
							MMPrintString("\"");
						}
						else if (nsm->type == T_STRUCT)
						{
							MMPrintString("(nested struct - use deeper access)");
						}
						MMPrintString("\r\n");
					}
				}
				else if (member_elements == 1)
				{
					// Simple member (not an array)
					sprintf(buf, "  .%s = ", sm->name);
					MMPrintString(buf);

					if (sm->type == T_INT)
					{
						long long int val = *(long long int *)member_ptr;
						sprintf(buf, "%lld", val);
						MMPrintString(buf);
					}
					else if (sm->type == T_NBR)
					{
						MMFLOAT val = *(MMFLOAT *)member_ptr;
						FloatToStr(buf, val, 0, STR_AUTO_PRECISION, ' '); // pico printf %g is broken; use MMBasic's formatter
						MMPrintString(buf);								  // FloatToStr emits '-' for negatives and no leading char for positives
					}
					else if (sm->type == T_STR)
					{
						MMPrintString("\"");
						// String: first byte is length
						int len = *member_ptr;
						for (int c = 0; c < len; c++)
						{
							char ch[2] = {member_ptr[c + 1], 0};
							MMPrintString(ch);
						}
						MMPrintString("\"");
					}
					MMPrintString("\r\n");
				}
				else
				{
					// Array member
					sprintf(buf, "  .%s() = ", sm->name);
					MMPrintString(buf);

					int elem_size;
					if (sm->type == T_STR)
						elem_size = sm->size + 1; // +1 for length byte
					else
						elem_size = sm->size;

					for (int ai = 0; ai < member_elements; ai++)
					{
						unsigned char *arr_ptr = member_ptr + (ai * elem_size);

						if (ai > 0)
							MMPrintString(", ");

						if (sm->type == T_INT)
						{
							long long int val = *(long long int *)arr_ptr;
							sprintf(buf, "%lld", val);
							MMPrintString(buf);
						}
						else if (sm->type == T_NBR)
						{
							MMFLOAT val = *(MMFLOAT *)arr_ptr;
							FloatToStr(buf, val, 0, STR_AUTO_PRECISION, ' '); // pico printf %g is broken; use MMBasic's formatter
							MMPrintString(buf);								  // FloatToStr emits '-' for negatives and no leading char for positives
						}
						else if (sm->type == T_STR)
						{
							MMPrintString("\"");
							int len = *arr_ptr;
							for (int c = 0; c < len; c++)
							{
								char ch[2] = {arr_ptr[c + 1], 0};
								MMPrintString(ch);
							}
							MMPrintString("\"");
						}
					}
					MMPrintString("\r\n");
				}
			}
		}
	}
	else if ((p = checkstring(cmdline, (unsigned char *)"EXTRACT")) != NULL)
	{
		// STRUCT EXTRACT structarray().membername, destarray()
		// Extracts a single member from each structure in an array into a simple array
		// This allows structure data to be used with commands that expect contiguous arrays
		// (e.g., LINE PLOT, MATH commands)
		int src_idx, dst_idx, struct_type, struct_size;
		unsigned char *tp;
		int member_type, member_offset, member_size;
		int src_num_elements, dst_num_elements;
		unsigned char *src_base, *dst_base;

		skipspace(p);

		// Get source struct array with member access: structarray().membername
		// findvar will resolve the member access and set g_StructMemberType/Offset/Size
		findvar(p, V_FIND | V_NOFIND_ERR | V_EMPTY_OK);
		src_idx = g_VarIndex;

		// Check it's a struct array with member access
		if (!(VREC(src_idx)->type & T_STRUCT))
			error("Expected a structure array");
		if (DimIsScalar(RAW_DIM((*VREC(src_idx)), 0)))
			error("Expected a structure array, not a single structure");
		if (!DimIsEnd(RAW_DIM((*VREC(src_idx)), 1)))
			error("Only 1-dimensional structure arrays are supported");
		if (g_StructMemberType == 0)
			error("Expected structarray().membername syntax");

		// Get member info from globals set by findvar
		member_type = g_StructMemberType;
		member_offset = g_StructMemberOffset;
		member_size = g_StructMemberSize;

		// Member cannot be a nested struct
		if (member_type == T_STRUCT)
			error("Cannot extract nested structure member");

		struct_type = (int)VREC(src_idx)->size;
		struct_size = g_structtbl[struct_type]->total_size;

		// Calculate number of source elements
		src_num_elements = DimElements(RAW_DIM((*VREC(src_idx)), 0));
		src_base = VREC(src_idx)->val.s;

		// Skip past structarray().membername to find the comma
		tp = skipvar(p, false);
		skipspace(tp);

		if (*tp != ',')
			error("Expected comma and destination array");
		tp++;
		skipspace(tp);

		// Get destination array with empty ()
		dst_base = findvar(tp, V_FIND | V_NOFIND_ERR | V_EMPTY_OK);
		dst_idx = g_VarIndex;

		// Check destination is a simple array (not struct)
		if (VREC(dst_idx)->type & T_STRUCT)
			error("Destination must be a simple array, not a structure");
		if (DimIsScalar(RAW_DIM((*VREC(dst_idx)), 0)))
			error("Destination must be an array");
		if (!DimIsEnd(RAW_DIM((*VREC(dst_idx)), 1)))
			error("Destination must be a 1-dimensional array");

		// Calculate destination array size
		dst_num_elements = DimElements(RAW_DIM((*VREC(dst_idx)), 0));

		// Check cardinality matches
		if (dst_num_elements != src_num_elements)
			error("Arrays must have the same size (source=%, dest=%)", src_num_elements, dst_num_elements);

		// Check types match
		int dst_type = VREC(dst_idx)->type & (T_INT | T_NBR | T_STR);
		if (dst_type != member_type)
			error("Type mismatch: structure member and destination array must have same type");

		// For strings, check length matches
		if (member_type == T_STR)
		{
			int dst_str_size = VREC(dst_idx)->size; // max string length for dest array
			if (dst_str_size != member_size)
				error("String length mismatch: member length=%, array length=%", member_size, dst_str_size);
		}

		// Perform the extraction
		if (member_type == T_INT)
		{
			long long int *dst = (long long int *)dst_base;
			for (int i = 0; i < src_num_elements; i++)
			{
				unsigned char *src_elem = src_base + (i * struct_size) + member_offset;
				dst[i] = *(long long int *)src_elem;
			}
		}
		else if (member_type == T_NBR)
		{
			MMFLOAT *dst = (MMFLOAT *)dst_base;
			for (int i = 0; i < src_num_elements; i++)
			{
				unsigned char *src_elem = src_base + (i * struct_size) + member_offset;
				dst[i] = *(MMFLOAT *)src_elem;
			}
		}
		else if (member_type == T_STR)
		{
			int str_size = member_size + 1; // +1 for length byte
			for (int i = 0; i < src_num_elements; i++)
			{
				unsigned char *src_elem = src_base + (i * struct_size) + member_offset;
				unsigned char *dst_elem = dst_base + (i * str_size);
				memcpy(dst_elem, src_elem, str_size);
			}
		}
	}
	else if ((p = checkstring(cmdline, (unsigned char *)"INSERT")) != NULL)
	{
		// STRUCT INSERT srcarray(), structarray().membername
		// Inserts values from a simple array into the specified member of each structure element
		// This is the reverse of STRUCT EXTRACT
		int src_idx, dst_idx, struct_type, struct_size;
		unsigned char *tp;
		int member_type, member_offset, member_size;
		int src_num_elements, dst_num_elements;
		unsigned char *src_base, *dst_base;

		skipspace(p);

		// Get source simple array variable with empty ()
		src_base = findvar(p, V_FIND | V_NOFIND_ERR | V_EMPTY_OK);
		src_idx = g_VarIndex;

		// Check source is a simple array (not struct)
		if (VREC(src_idx)->type & T_STRUCT)
			error("Source must be a simple array, not a structure");
		if (DimIsScalar(RAW_DIM((*VREC(src_idx)), 0)))
			error("Source must be an array");
		if (!DimIsEnd(RAW_DIM((*VREC(src_idx)), 1)))
			error("Source must be a 1-dimensional array");

		// Calculate source array size
		src_num_elements = DimElements(RAW_DIM((*VREC(src_idx)), 0));
		int src_type = VREC(src_idx)->type & (T_INT | T_NBR | T_STR);
		int src_str_size = VREC(src_idx)->size; // for strings

		// Skip past source array to find comma
		tp = skipvar(p, false);
		skipspace(tp);

		if (*tp != ',')
			error("Expected comma after source array");
		tp++;
		skipspace(tp);

		// Get destination struct array with member access: structarray().membername
		// findvar will resolve the member access and set g_StructMemberType/Offset/Size
		dst_base = findvar(tp, V_FIND | V_NOFIND_ERR | V_EMPTY_OK);
		dst_idx = g_VarIndex;

		// Check it's a struct array with member access
		if (!(VREC(dst_idx)->type & T_STRUCT))
			error("Expected a structure array");
		if (DimIsScalar(RAW_DIM((*VREC(dst_idx)), 0)))
			error("Expected a structure array, not a single structure");
		if (!DimIsEnd(RAW_DIM((*VREC(dst_idx)), 1)))
			error("Only 1-dimensional structure arrays are supported");
		if (g_StructMemberType == 0)
			error("Expected structarray().membername syntax");

		// Get member info from globals set by findvar
		member_type = g_StructMemberType;
		member_offset = g_StructMemberOffset;
		member_size = g_StructMemberSize;

		// Member cannot be a nested struct
		if (member_type == T_STRUCT)
			error("Cannot insert into nested structure member");

		struct_type = (int)VREC(dst_idx)->size;
		struct_size = g_structtbl[struct_type]->total_size;

		// Calculate number of destination elements
		dst_num_elements = DimElements(RAW_DIM((*VREC(dst_idx)), 0));

		// Use dst_base from the struct variable, not from member resolution
		dst_base = VREC(dst_idx)->val.s;

		// Check cardinality matches
		if (src_num_elements != dst_num_elements)
			error("Arrays must have the same size (source=%, dest=%)", src_num_elements, dst_num_elements);

		// Check types match
		if (src_type != member_type)
			error("Type mismatch: source array and structure member must have same type");

		// For strings, check length matches
		if (member_type == T_STR)
		{
			if (src_str_size != member_size)
				error("String length mismatch: array length=%, member length=%", src_str_size, member_size);
		}

		// Perform the insertion
		if (member_type == T_INT)
		{
			long long int *src = (long long int *)src_base;
			for (int i = 0; i < dst_num_elements; i++)
			{
				unsigned char *dst_elem = dst_base + (i * struct_size) + member_offset;
				*(long long int *)dst_elem = src[i];
			}
		}
		else if (member_type == T_NBR)
		{
			MMFLOAT *src = (MMFLOAT *)src_base;
			for (int i = 0; i < dst_num_elements; i++)
			{
				unsigned char *dst_elem = dst_base + (i * struct_size) + member_offset;
				*(MMFLOAT *)dst_elem = src[i];
			}
		}
		else if (member_type == T_STR)
		{
			int str_size = member_size + 1; // +1 for length byte
			for (int i = 0; i < dst_num_elements; i++)
			{
				unsigned char *src_elem = src_base + (i * str_size);
				unsigned char *dst_elem = dst_base + (i * struct_size) + member_offset;
				memcpy(dst_elem, src_elem, str_size);
			}
		}
	}
	else
	{
		error("Unknown STRUCT subcommand");
	}
}

// Parse a structure member definition line (called from PrepareProgramExt)
// Line format: membername[(dim1[,dim2,...])] AS type [LENGTH n]
// Returns: NULL if valid member parsed, error message string if error
const char *ParseStructMember(unsigned char *p, struct s_structdef *sd)
{
	unsigned char name[MAXVARLEN + 1];
	int namelen = 0;
	int type = T_NOTYPE;
	int size = 0;
	int offset;
	struct s_structmember *sm;
	short dims[MAXDIM] = {0};
	int ndims = 0;
	int array_elements = 1;

	if (sd->num_members >= MAX_STRUCT_MEMBERS)
		return "Too many members in TYPE";

	skipspace(p);

	// Parse member name
	if (issymbol(*p))
	{
		const unsigned char *s;
		int l;
		p = NameView(p, &s, &l);
		if (l > MAXVARLEN)
			return "Invalid member definition in TYPE"; // as a name too long to read would be
		while (namelen < l)
		{
			name[namelen] = mytoupper(s[namelen]);
			namelen++;
		}
	}
	else
	{
		if (!isnamestart(*p))
			return "Invalid member definition in TYPE"; // Not a valid member definition

		while (isnamechar(*p) && *p != '(' && namelen < MAXVARLEN)
		{
			name[namelen++] = mytoupper(*p++);
		}
	}
	name[namelen] = 0;

	skipspace(p);

	// Check for array dimensions
	if (*p == '(')
	{
		p++; // Skip opening parenthesis
		skipspace(p);

		while (*p && *p != ')' && ndims < MAXDIM)
		{
			// Parse dimension value manually (can't use getint during preprocess)
			int dim = 0;
			int have_digits = 0;
			while (*p >= '0' && *p <= '9')
			{
				dim = dim * 10 + (*p - '0');
				have_digits = 1;
				p++;
			}
			if (!have_digits)
				return "Dimensions";
#if DIM_DECODE_ENABLED
			// an upper bound equal to OPTION BASE is a single element dimension
			if (dim < g_OptionBase)
#else
			if (dim <= g_OptionBase)
#endif
				return "Dimensions";
			dims[ndims++] = DimEncode(dim);
			array_elements *= (dim + 1 - g_OptionBase); // Account for OPTION BASE

			skipspace(p);
			if (*p == ',')
			{
				p++;
				skipspace(p);
			}
		}

		if (*p == ')')
			p++; // Skip closing parenthesis
		skipspace(p);
	}

	skipspace(p);

	// Expect AS keyword (tokenized or literal)
	unsigned char *asp;
	if (*p == tokenAS)
	{
		p++; // Skip past token
	}
	else if ((asp = checkstring(p, (unsigned char *)"AS")) != NULL)
	{
		p = asp; // Skip past literal AS (text, or a symbol - see Symbols.h)
	}
	else
	{
		return "Invalid member definition in TYPE"; // Not a valid member definition (no AS keyword)
	}
	skipspace(p);

	// Parse type (checkstring handles both tokenized and literal forms)
	unsigned char *tp;
	if ((tp = checkstring(p, (unsigned char *)"INTEGER")) != NULL ||
		(tp = checkstring(p, (unsigned char *)"INT")) != NULL)
	{
		type = T_INT;
		size = sizeof(long long int);
		p = tp;
	}
	else if ((tp = checkstring(p, (unsigned char *)"FLOAT")) != NULL)
	{
		type = T_NBR;
		size = sizeof(MMFLOAT);
		p = tp;
	}
	else if ((tp = checkstring(p, (unsigned char *)"STRING")) != NULL)
	{
		type = T_STR;
		p = tp;
		skipspace(p);
		// Check for STRING LENGTH n (consistent with DIM syntax)
		if ((tp = checkstring(p, (unsigned char *)"LENGTH")) != NULL)
		{
			p = tp;
			skipspace(p);
			// Parse the size number manually (can't use getint during preprocess)
			size = 0;
			while (*p >= '0' && *p <= '9')
			{
				size = size * 10 + (*p - '0');
				p++;
			}
			if (size < 1)
				size = 1;
			if (size > MAXSTRLEN)
				size = MAXSTRLEN;
		}
		else
		{
			size = MAXSTRLEN; // Default string length
		}
	}
	else
	{
		// Check if it's a previously defined structure type
		unsigned char typename[MAXVARLEN + 1];
		int typenamelen = 0;
		unsigned char *tp2 = p;

		// Parse the type name
		if (issymbol(*tp2))
		{
			const unsigned char *s;
			int l;
			tp2 = NameView(tp2, &s, &l);
			while (typenamelen < l && typenamelen < MAXVARLEN)
			{
				typename[typenamelen] = mytoupper(s[typenamelen]);
				typenamelen++;
			}
		}
		else
			while (isnamechar(*tp2) && typenamelen < MAXVARLEN)
			{
				typename[typenamelen++] = mytoupper(*tp2++);
			}
		typename[typenamelen] = 0;

		if (typenamelen > 0)
		{
			// Search for this type name in already-defined struct types
			int nested_idx = -1;
			for (int i = 0; i < g_structcnt; i++)
			{
				if (g_structtbl[i] != NULL && strcmp((char *)typename, (char *)g_structtbl[i]->name) == 0)
				{
					nested_idx = i;
					break;
				}
			}

			if (nested_idx >= 0)
			{
				// Found a nested structure type
				type = T_STRUCT;
				size = nested_idx; // Store struct type index in size field
				p = tp2;
			}
			else
			{
				return "Unknown type in TYPE definition";
			}
		}
		else
		{
			return "Unknown type in TYPE definition";
		}
	}

	// Calculate offset (align to natural boundary)
	offset = sd->total_size;
	// Align integers, floats, and nested structures to 8-byte boundary
	if ((type == T_INT || type == T_NBR || type == T_STRUCT) && (offset % 8) != 0)
	{
		offset = ((offset / 8) + 1) * 8;
	}

	// Add the member
	sm = &sd->members[sd->num_members];
	memcpy(sm->name, name, namelen + 1);
	sm->type = type;
	sm->size = size;
	sm->offset = offset;

	// Store array dimensions
	for (int i = 0; i < MAXDIM; i++)
	{
		RAW_DIM(*sm, i) = dims[i];
	}

	sd->num_members++;

	// Update total size (accounting for array elements)
	if (type == T_STR)
		sd->total_size = offset + (size + 1) * array_elements; // +1 for length byte per element
	else if (type == T_STRUCT)
	{
		// For nested structures, size field contains the struct type index
		int nested_size = g_structtbl[size]->total_size;
		sd->total_size = offset + nested_size * array_elements;
	}
	else
		sd->total_size = offset + size * array_elements;

	return NULL; // Successfully parsed a member (NULL means no error)
}

// Helper function to find a structure type by name (RP2350 only)
#ifdef rp2350
int FindStructType(unsigned char *name)
#else
int MIPS16 FindStructType(unsigned char *name)
#endif
{
	int i, namelen = 0;
	unsigned char uname[MAXVARLEN + 1];

	// Convert to uppercase for comparison
	if (issymbol(*name))
	{
		const unsigned char *s;
		int l;
		NameView(name, &s, &l);
		while (namelen < l && s[namelen] != '.' && namelen < MAXVARLEN)
		{
			uname[namelen] = mytoupper(s[namelen]);
			namelen++;
		}
	}
	else
		while (isnamechar(*name) && *name != '.' && namelen < MAXVARLEN)
		{
			uname[namelen++] = mytoupper(*name++);
		}
	uname[namelen] = 0;

	for (i = 0; i < g_structcnt; i++)
	{
		if (strcmp((char *)uname, (char *)g_structtbl[i]->name) == 0)
			return i;
	}
	return -1;
}

// Helper function to find a member within a structure definition (RP2350 only)
// Returns member index or -1 if not found
// Also sets *member_type, *member_offset, *member_size if found
// member_dims should point to array of MAXDIM shorts, will be filled with dimensions
#ifdef rp2350
int FindStructMember(int struct_idx, unsigned char *membername, int *member_type, int *member_offset, int *member_size, short *member_dims)
#else
int MIPS16 FindStructMember(int struct_idx, unsigned char *membername, int *member_type, int *member_offset, int *member_size, short *member_dims)
#endif
{
	int i, namelen = 0;
	unsigned char uname[MAXVARLEN + 1];
	struct s_structdef *sd;

	if (struct_idx < 0 || struct_idx >= g_structcnt)
		return -1;

	sd = g_structtbl[struct_idx];

	// Convert member name to uppercase (stop at '.', '(' or end of name)
	while (isnamechar(*membername) && *membername != '.' && *membername != '(' && namelen < MAXVARLEN)
	{
		uname[namelen++] = mytoupper(*membername++);
	}
	uname[namelen] = 0;

	// Search for member
	for (i = 0; i < sd->num_members; i++)
	{
		if (strcmp((char *)uname, (char *)sd->members[i].name) == 0)
		{
			if (member_type)
				*member_type = sd->members[i].type;
			if (member_offset)
				*member_offset = sd->members[i].offset;
			if (member_size)
				*member_size = sd->members[i].size;
			if (member_dims)
			{
				for (int j = 0; j < MAXDIM; j++)
				{
					member_dims[j] = RAW_DIM(sd->members[i], j);
				}
			}
			return i;
		}
	}
	return -1;
}

// STRUCT(FIND array(), membername$, value [, start])
// General structure function with subfunctions
// FIND: Searches a struct array for an element where the specified member equals the value
//       Returns the index of the first match (starting from 'start'), or -1 if not found
//       Optional 'start' parameter allows iteration through multiple matches
#ifdef rp2350
void fun_struct(void)
#else
void MIPS16 fun_struct(void)
#endif
{
	unsigned char *p;

	// Check for FIND subfunction: STRUCT(FIND array().member, value [, start] [, size])
	// argc==3: array().member, value (simple match)
	// argc==5: array().member, value, start (simple match with start index)
	// argc==7: array().member, value [, start], size (regex match, start optional)
	if ((p = checkstring(ep, (unsigned char *)"FIND")) != NULL)
	{
		unsigned char *member_base;
		int var_idx, struct_type, struct_size;
		int member_type, member_offset, member_size;
		int num_elements, i, start_idx;
		int use_regex = 0;
		char *text_cstr = NULL, *pattern_cstr = NULL;
		void *size_var = NULL;
		int64_t *size_var_int = NULL;
		MMFLOAT *size_var_float = NULL;

		// Parse remaining arguments: array().member, value [, start] [, size]
		getcsargs(&p, 7); // array().member, value [, start] [, size] = up to 7 tokens
		if (argc != 3 && argc != 5 && argc != 7)
			error("Syntax: STRUCT(FIND array().member, value [, start] [, size])");

		// Determine if regex mode (argc==7 means regex with size variable)
		if (argc == 7)
		{
#ifdef PICOMITEMIN
			error("Regular expressions not supported on PICOMITEMIN");
#endif
			use_regex = 1;
		}

		// Get the struct array member variable (argv[0])
		// This uses findvar which will populate g_StructMemberOffset and g_StructMemberSize
		member_base = findvar(argv[0], V_FIND | V_NOFIND_ERR | V_EMPTY_OK);
		var_idx = g_VarIndex;

		if (!(VREC(var_idx)->type & T_STRUCT))
			error("Expected a structure array");

		if (DimIsScalar(RAW_DIM((*VREC(var_idx)), 0)))
			error("Expected an array of structures");

		// Check that a member was specified (findvar sets g_StructMemberOffset)
		if (g_StructMemberOffset < 0)
			error("Must specify a member (e.g., array().membername)");

		struct_type = (int)VREC(var_idx)->size;
		struct_size = g_structtbl[struct_type]->total_size;
		member_offset = g_StructMemberOffset;
		member_size = g_StructMemberSize;

		// Get array base pointer (member_base points to member in element 0)
		unsigned char *array_base = member_base - member_offset;

		// Calculate number of elements
		num_elements = 1;
		for (int d = 0; d < MAXDIM && !DimIsEnd(RAW_DIM((*VREC(var_idx)), d)); d++)
		{
			num_elements *= DimElements(RAW_DIM((*VREC(var_idx)), d));
		}

		// Determine member type from member_size and structure definition
		// member_size > 8 means string (includes length byte)
		if (member_size > 8)
		{
			member_type = T_STR;
		}
		else
		{
			// Check if the member is integer or float by looking at the structure definition
			struct s_structdef *sd = g_structtbl[struct_type];
			member_type = T_NBR; // default
			for (int m = 0; m < sd->num_members; m++)
			{
				if (sd->members[m].offset == member_offset)
				{
					member_type = sd->members[m].type & (T_INT | T_NBR | T_STR);
					break;
				}
			}
		}

		// Get search value and determine its type (argv[2])
		MMFLOAT f;
		long long int i64;
		unsigned char *s = NULL;
		int t = T_NOTYPE;
		evaluate(argv[2], &f, &i64, &s, &t, false);
		if (t & T_STR)
			s = argstringkept(s, argv, argc, 2);

		// Get optional start index (argv[4] if provided and non-empty)
		// For regex mode (argc==7): start is in argv[4] (optional), size var is in argv[6]
		// For simple mode (argc==5): start is in argv[4]
		start_idx = 0;
		if (argc >= 5 && *argv[4])
		{
			start_idx = getint(argv[4], g_OptionBase, g_OptionBase + num_elements) - g_OptionBase;
			// If start is past end of array, return -1 immediately
			if (start_idx >= num_elements)
			{
				targ = T_INT;
				iret = -1;
				return;
			}
		}

		// For regex mode, get the size variable (argv[6])
		if (use_regex)
		{
			if (member_type != T_STR)
				error("Regex search only works with string members");
			if (!(t & T_STR))
				error("Regex pattern must be a string");

			int size_vtype;
			size_var = findvar(argv[6], V_FIND);
			size_vtype = VREC(g_VarIndex)->type;
#ifdef STRUCTENABLED
			if (g_StructMemberType != 0)
				size_vtype = g_StructMemberType;
#endif
			if (!(size_vtype & (T_NBR | T_INT)))
				error("Size variable must be numeric");
			if (size_vtype & T_INT)
				size_var_int = size_var;
			else
				size_var_float = size_var;
		}

		// Search the array starting from start_idx
		targ = T_INT;
		for (i = start_idx; i < num_elements; i++)
		{
			unsigned char *elem_ptr = array_base + (i * struct_size);
			unsigned char *member_ptr = elem_ptr + member_offset;

			if (member_type == T_INT)
			{
				long long int val = *(long long int *)member_ptr;
				long long int search_val = 0;
				if (t & T_INT)
					search_val = i64;
				else if (t & T_NBR)
					search_val = (long long int)f;
				else
					error("Type mismatch: expected numeric value");

				if (val == search_val)
				{
					iret = i + g_OptionBase;
					return;
				}
			}
			else if (member_type == T_NBR)
			{
				MMFLOAT val = *(MMFLOAT *)member_ptr;
				MMFLOAT search_val = 0;
				if (t & T_NBR)
					search_val = f;
				else if (t & T_INT)
					search_val = (MMFLOAT)i64;
				else
					error("Type mismatch: expected numeric value");

				if (val == search_val)
				{
					iret = i + g_OptionBase;
					return;
				}
			}
			else if (member_type == T_STR)
			{
				unsigned char *val = member_ptr; // Points to length byte

				if (use_regex)
				{
					// Regex search mode
					int match_length;
					if (text_cstr == NULL)
					{ // (once: two for each element filled the list of temporary blocks)
						text_cstr = GetTempMemory(STRINGSIZE);
						pattern_cstr = GetTempMemory(STRINGSIZE);
					}

					// Convert MMBasic string to C string
					memcpy(text_cstr, val + 1, *val);
					text_cstr[*val] = '\0';

					// Convert pattern (s is MMBasic string)
					memcpy(pattern_cstr, s + 1, *s);
					pattern_cstr[*s] = '\0';

					int match_idx = re_match(pattern_cstr, text_cstr, &match_length);

					if (match_idx != -1)
					{
						// Found a match - update size variable with match length
						if (size_var_float)
							*size_var_float = (MMFLOAT)match_length;
						else
							*size_var_int = (int64_t)match_length;
						iret = i + g_OptionBase;
						return;
					}
				}
				else
				{
					// Simple string match
					if (!(t & T_STR))
						error("Type mismatch: expected string value");

					// Compare strings (MMBasic string format: first byte is length)
					if (*val == *s && memcmp(val + 1, s + 1, *s) == 0)
					{
						iret = i + g_OptionBase;
						return;
					}
				}
			}
		}

		// Not found - set size to 0 for regex mode
		if (use_regex)
		{
			if (size_var_float)
				*size_var_float = 0.0;
			else
				*size_var_int = 0;
		}
		iret = -1;
		return;
	}

	// Check for OFFSET subfunction: STRUCT(OFFSET typename$, element$)
	if ((p = checkstring(ep, (unsigned char *)"OFFSET")) != NULL)
	{
		unsigned char *typename_str, *element_str;
		int i, member_type, member_offset, member_size;

		// Parse remaining arguments: typename$, element$
		getcsargs(&p, 3); // typename$, element$ = 3 tokens
		if (argc != 3)
			error("Syntax: STRUCT(OFFSET typename@, element@)", '$', '$'); // error()'s codes as text go in as @ arguments (issue #111)

		// Get the structure type name (argv[0])
		typename_str = getstringkept(argv, argc, 0);

		// Get the element/member name (argv[2])
		element_str = getstring(argv[2]);

		// Search for the structure type by name
		for (i = 0; i < g_structcnt; i++)
		{
			if (g_structtbl[i] != NULL &&
				strlen((char *)g_structtbl[i]->name) == *typename_str &&
				strncasecmp((char *)g_structtbl[i]->name, (char *)(typename_str + 1), *typename_str) == 0)
			{
				// Found the structure type, now find the member
				int member_idx = FindStructMember(i, element_str + 1, &member_type, &member_offset, &member_size, NULL);
				if (member_idx < 0)
					error("Member not found in structure");
				targ = T_INT;
				iret = member_offset;
				return;
			}
		}

		error("Structure type not found");
	}

	// Check for SIZEOF subfunction: STRUCT(SIZEOF typename$)
	if ((p = checkstring(ep, (unsigned char *)"SIZEOF")) != NULL)
	{
		unsigned char *typename_str;
		int i;

		// Parse remaining argument: typename$
		getcsargs(&p, 1); // typename$ = 1 token
		if (argc != 1)
			error("Syntax: STRUCT(SIZEOF typename@)", '$'); // error()'s codes as text go in as @ arguments (issue #111)

		// Get the structure type name (argv[0])
		typename_str = getstring(argv[0]);

		// Search for the structure type by name
		for (i = 0; i < g_structcnt; i++)
		{
			if (g_structtbl[i] != NULL &&
				strlen((char *)g_structtbl[i]->name) == *typename_str &&
				strncasecmp((char *)g_structtbl[i]->name, (char *)(typename_str + 1), *typename_str) == 0)
			{
				targ = T_INT;
				iret = g_structtbl[i]->total_size;
				return;
			}
		}

		error("Structure type not found");
	}

	// Check for TYPE subfunction: STRUCT(TYPE typename$, element$)
	// Returns T_INT, T_NBR or T_STR for the base type of the element
	if ((p = checkstring(ep, (unsigned char *)"TYPE")) != NULL)
	{
		unsigned char *typename_str, *element_str;
		int i, member_type, member_offset, member_size;

		// Parse remaining arguments: typename$, element$
		getcsargs(&p, 3); // typename$, element$ = 3 tokens
		if (argc != 3)
			error("Syntax: STRUCT(TYPE typename@, element@)", '$', '$'); // error()'s codes as text go in as @ arguments (issue #111)

		// Get the structure type name (argv[0])
		typename_str = getstringkept(argv, argc, 0);

		// Get the element/member name (argv[2])
		element_str = getstring(argv[2]);

		// Search for the structure type by name
		for (i = 0; i < g_structcnt; i++)
		{
			if (g_structtbl[i] != NULL &&
				strlen((char *)g_structtbl[i]->name) == *typename_str &&
				strncasecmp((char *)g_structtbl[i]->name, (char *)(typename_str + 1), *typename_str) == 0)
			{
				// Found the structure type, now find the member
				int member_idx = FindStructMember(i, element_str + 1, &member_type, &member_offset, &member_size, NULL);
				if (member_idx < 0)
					error("Member not found in structure");
				targ = T_INT;
				// Return only the base type (T_INT, T_NBR or T_STR)
				iret = member_type & (T_INT | T_NBR | T_STR);
				return;
			}
		}

		error("Structure type not found");
	}

	error("Unknown STRUCT subfunction");
}
#endif // rp2350

/**
 * @cond
 * The following section will be excluded from the documentation.
 */

// utility function used by llist() below
// it copys a command or function honouring the case selected by the user
void strCopyWithCase(char *d, char *s)
{
	if (Option.Listcase == CONFIG_LOWER)
	{
		while (*s)
			*d++ = tolower(*s++);
	}
	else if (Option.Listcase == CONFIG_UPPER)
	{
		while (*s)
			*d++ = mytoupper(*s++);
	}
	else
	{
		while (*s)
			*d++ = *s++;
	}
	*d = 0;
}

int format_string(char *c, int n)
{
	int count = 0;
	n -= 2;
	int len = strlen(c);
	if (*c == 0)
		return 0;
	char *result = GetMemory(len * 2); // Allocate enough space for the modified string
	int pos = 0, start = 0;

	while (start < len)
	{
		int split_pos = start + n - 1;

		if (split_pos >= len)
		{ // If remaining text fits in one line
			strcpy(result + pos, c + start);
			pos += strlen(c + start);
			break;
		}

		while (split_pos > start && !(c[split_pos] == ' ' || c[split_pos] == ','))
		{
			split_pos--; // Try to find a space to break at
		}

		if (split_pos == start)
		{
			split_pos = start + n - 1; // No space found, force a split
		}

		strncpy(result + pos, c + start, split_pos - start + 1);
		pos += (split_pos - start + 1);

		start = split_pos + 1;

		if (start < len)
		{ // Only add underscore if not the last substring
			result[pos++] = ' ';
			result[pos++] = Option.continuation;
			result[pos++] = '\n';
			count++;
		}
	}

	result[pos] = '\0';
	strcpy(c, result);
	FreeMemory((void *)result);
	return count;
}
/* the MM. names back in place of the ~(A) codes tokenise() made of them: false, and the line as it was, if it would not fit */
static bool MIPS16 replaceAlpha(char *str, const char *const replacements[MMEND])
{
	char buffer[STRINGSIZE]; // Buffer to store the modified string
	int bufferIndex = 0;

	for (int i = 0; str[i];)
	{
		const char *from = &str[i];
		int n = 1;
		// Check for the pattern "~(X)" where X is an uppercase letter
		if (str[i] == '~' && str[i + 1] == '(' && isupper((int)str[i + 2]) && str[i + 3] == ')' && str[i + 2] - 'A' < MMEND)
		{
			from = replacements[str[i + 2] - 'A'];
			n = strlen(from);
			i += 4; // Move past "~(X)"
		}
		else
			i++;
		if (bufferIndex + n > MAXSTRLEN)
			return false;
		memcpy(&buffer[bufferIndex], from, n);
		bufferIndex += n;
	}
	buffer[bufferIndex] = '\0'; // Null-terminate the buffer
	strcpy(str, buffer);		// Copy the buffer back into the original string
	return true;
}

/* A line being listed.  It has a buffer of STRINGSIZE: what does not fit is left out, with everything after it. */
typedef struct
{
	unsigned char *b, *start, *end; // where the next character goes, and the buffer
	bool full;
} listline_t;

static void MIPS16 __attribute__((noinline)) ListPut(listline_t *l, const void *s, int n)
{
	if (l->full || n > l->end - l->b)
	{
		if (*(const char *)s != ' ') // (spaces on the end of the line are not listed, so they need no room)
			l->full = true;
		return;
	}
	memcpy(l->b, s, n);
	l->b += n;
}

/* the line at p, as text, to l; returns the start of the next line.  tight: the short form, see llist() */
static unsigned char *MIPS16 ListExpand(listline_t *l, unsigned char *p, bool tight)
{
	int n, firstnonwhite = true;
	char s[MAXKEYLEN];

	while (1)
	{
		if (*p == T_NEWLINE)
		{
			p += T_NEWLINE_HDR;
			firstnonwhite = true;
			continue;
		}

		if (*p == T_LINENBR)
		{
			IntToStr(s, ((p[1]) << 8) | (p[2]), 10); // get the line number
			p += 3;									 // and step over the number
			ListPut(l, s, strlen(s));
			if (*p != ' ' && !tight)
				ListPut(l, " ", 1);
		}

		if (*p == T_LABEL)
		{ // got a label
			n = p[1];
			ListPut(l, p + 2, n); // copy to the buffer
			p += n + 2;
			ListPut(l, ":", 1); // terminate with a colon
			if (*p && *p != ' ' && !tight)
				ListPut(l, " ", 1); // and a space if necessary
			firstnonwhite = true;
		} // this deliberately drops through in case the label is the only thing on the line

		if (*p >= C_BASETOKEN)
		{
			if (firstnonwhite)
			{
				CommandToken tkn = commandtbl_decode(p);
				p += sizeof(CommandToken);
				firstnonwhite = false;
				if (tkn == GetCommandValue((unsigned char *)"Let") && !LetNeeded(p))
					continue; // use nothing if it LET
				if (tight && tkn == GetCommandValue((unsigned char *)"Print"))
				{
					ListPut(l, "? ", *p == ' ' ? 2 : 1); // (tokenise() takes one space after the ?)
					continue;
				}
				strCopyWithCase(s, (char *)commandname(tkn)); // expand the command (if it is not LET)
				if (*s == '_')
				{
					if (!strncasecmp(&s[1], "SIDE SET", 8) ||
						!strncasecmp(&s[1], "END PROGRAM", 11) ||
						!strncasecmp(&s[1], "WRAP", 4) ||
						!strncasecmp(&s[1], "LINE", 4) ||
						!strncasecmp(&s[1], "PROGRAM", 7) ||
						!strncasecmp(&s[1], "LABEL", 5))
						*s = '.';
					else if (s[1] == '(')
						*s = '&';
				}
				ListPut(l, s, strlen(s));
				// add a space to the end of the command name
				int c = *p >= C_BASETOKEN ? *tokenname(*p) : *p; // what follows
				// (in the short form only one that is needed: not to join a name, its type or an MM. function (~), and
				// .PROGRAM and the like are not recognised without it)
				if (l->b > l->start && isalpha(l->b[-1]) && (!tight || c == ' ' || c == '~' || isnameend(c) || issymbol(c) || *s == '.'))
					ListPut(l, " ", 1);
			}
			else
			{												  // not a command so must be a token
				strCopyWithCase(s, (char *)tokenname(*p)); // expand the token
				ListPut(l, s, strlen(s));
				firstnonwhite = (*p == tokenTHEN || *p == tokenELSE);
				p++;
			}
			continue;
		}

		// a symbol: its spelling (see Symbols.h)
		if (issymbol(*p))
		{
			n = l->full ? -1 : SymExpand(l->b, p, symbolsize(*p), l->end - l->b);
			if (n < 0)
				l->full = true;
			else
				l->b += n;
			p += symbolsize(*p);
			firstnonwhite = false;
			continue;
		}

		// hey, an ordinary char, just copy it to the output
		if (*p)
		{
			if (*p != ' ')
				firstnonwhite = false;
			if (!(tight && *p == ' ' && p[-1] == 0 && p[1] == 0)) // (the space tokenise() puts between two colons)
				ListPut(l, p, 1);
			p++;
			continue;
		}

		// at this point the char must be a zero
		// zero char can mean both a separator or end of line
		if (p[1] == T_NEWLINE || p[1] == 0)
			return ++p; // must be the end of a line - so return to the caller
		ListPut(l, ":", 1); // just a separator
		firstnonwhite = true;
		p++;
	}
}

// functions that tokenise() stores as another one with a selector, and how they list
static const char *const listas[][2] = {
	{"PEEK(INT8", "PEEK(BYTE"}, // (the first: a whole word)
	{"BASE$(2,", "BIN$("},
	{"BASE$(8,", "OCT$("},
	{"BASE$(16,", "HEX$("},
	{"SCHANGE$(L,", "LCASE$("},
	{"SCHANGE$(U,", "UCASE$("},
	{"TOPBOTTOM(I,", "MIN("},
	{"TOPBOTTOM(A,", "MAX("},
	{"SCHANGE$(E,", "LEFT$("},
	{"SCHANGE$(R,", "RIGHT$("},
	{"EOFLOCLOF(1,", "EOF("},
	{"EOFLOCLOF(2,", "LOC("},
	{"EOFLOCLOF(3,", "LOF("},
#ifdef RAYCASTER
	{"SPRITE(RAY,", "RAY("},
#endif
};

/* Expand the line at p into b, a buffer of STRINGSIZE; returns the start of the next line.

   A line can list as more characters than were typed: ? is stored as PRINT, and a space is added after a command and a
   label.  The longest that can be typed (MAXSTRLEN) would then not fit b, nor could it be read back from a file it was
   saved to.  So a line that would be longer than that is listed in its short form: ? for PRINT, and no space that is
   not needed.  That is never longer than what was typed, and it is stored again as the same line. */
unsigned char *MIPS16 llist(unsigned char *b, unsigned char *p)
{
	unsigned char *next;
	listline_t l;
	bool tight = false;

	while (1)
	{
		l.b = l.start = b;
		l.end = b + STRINGSIZE;
		l.full = false;
		next = ListExpand(&l, p, tight);
		while (l.b > b && l.b[-1] == ' ')
			--l.b; // eat any spaces on the end of the line
		if (l.b == l.end)
		{ // no room for the terminating zero
			l.full = true;
			--l.b;
		}
		*l.b = 0;
		if (!l.full || tight)
		{
			// (these make the line shorter, so they come before the MM. functions, which make it longer)
			for (unsigned int i = 0; i < sizeof(listas) / sizeof(listas[0]); i++)
				STR_REPLACE((char *)b, listas[i][0], listas[i][1], i ? 2 : 0);
			if (replaceAlpha((char *)b, overlaid_functions) || tight) // replace the user version of all the MM. functions
				return next;
		}
		tight = true;
	}
}

void execute_one_command(unsigned char *p)
{
	int i;

	CheckAbort();
	targ = T_CMD;
	skipspace(p); // skip any whitespace
	if (commandtbl_is_cmd(p)) // two token bytes that name a command: two adjacent operator tokens are not one
	{
		CommandToken cmd = commandtbl_decode(p);
		if (cmd == cmdWHILE || cmd == cmdDO || cmd == cmdFOR)
			error("Invalid inside THEN ... ELSE");
		cmdtoken = cmd;
		cmdline = p + sizeof(CommandToken);
		skipspace(cmdline);
		if (!SymAwareCommand(cmd))
			cmdline = SymExpandStatement(cmdline); // see Symbols.h
		commandtbl[cmd].fptr();					   // execute the command
	}
	else
	{
		if (!isnamestartsym(*p))
			error("Invalid character");
		i = FindSubFun(p, false); // it could be a defined command
		if (i >= 0)				  // >= 0 means it is a user defined command
			DefinedSubFun(false, p, i, NULL, NULL, NULL, NULL);
		else
			StandardError(36);
	}
	ClearTempMemory(); // at the end of each command we need to clear any temporary string vars
}

#ifdef LOADER
/* EXECUTE "RUN ...": the text after RUN if it names a loadable program, else NULL. Such a program comes back, so EXECUTE
   runs it as RUN itself does and the BASIC program goes on; its jump to the prompt's level is for a BASIC program, which
   replaces this one, and after it the statements that follow were never reached. The text is in a buffer of its own, as
   at the prompt those statements are in tknbuf, and a string left open at its end is closed, as EXECUTE does below. RUN
   alone, or with only arguments, has no name. (A function of its own for its stack: an EXECUTE can be inside another) */
static __attribute__((noinline)) unsigned char *ExecuteRunApp(unsigned char *p)
{
	unsigned char *text = GetTempStrMemory(), *copy = GetTempStrMemory();
	int open = 0;
	strcpy((char *)text, (char *)p);
	for (unsigned char *q = text; *q; q++)
		open ^= (*q == '"');
	if (open)
		strcat((char *)text, "\"");
	strcpy((char *)copy, (char *)text);
	getcsargs(&copy, 3);
	return (argc & 1) && *argv[0] && LoaderIsApp((char *)getCstring(argv[0])) ? text : NULL;
}
#endif

void execute(char *mycmd)
{
	//    char *temp_tknbuf;
	unsigned char *ttp = NULL;
	int i = 0, toggle = 0;
	//    temp_tknbuf = GetTempStrMemory();
	//    strcpy(temp_tknbuf, tknbuf);
	// first save the current token buffer in case we are in immediate mode
	// we have to fool the tokeniser into thinking that it is processing a program line entered at the console
	skipspace(mycmd);
	strcpy((char *)inpbuf, (const char *)getCstring((unsigned char *)mycmd)); // then copy the argument
	// the word RUN, not any text that starts with R, U, N (runs = 5, running = 1: issue #108)
	unsigned char *rp = checkstring(inpbuf, (unsigned char *)"RUN");
	if (rp == NULL)
	{ // convert the string to upper case
		while (inpbuf[i])
		{
			if (inpbuf[i] == 34)
			{
				if (toggle == 0)
					toggle = 1;
				else
					toggle = 0;
			}
			if (!toggle)
			{
				if (inpbuf[i] == ':')
					error((char *)"Only single statements allowed");
				inpbuf[i] = mytoupper(inpbuf[i]);
			}
			i++;
		}
		multi = false;
#ifdef USE_THREADS
		{ // A thread's line runs from a buffer of its own (Thread.c): the main program may be part way through one in
		  // tknbuf, waiting in a FUNCTION, which is kept here while the tokeniser uses it and put back before any
		  // statement runs. And an EXECUTE run from inside another (by a SUB that one called) keeps the outer one's
		  // line and its timeout. As the CMM2's (tests/threads/tdata.bas).
			unsigned char savetkn[STRINGSIZE];
			unsigned int savescrew = ScrewUpTimer;
			unsigned char *line = (unsigned char *)ThreadTokenBuffer();
			memcpy(savetkn, line, STRINGSIZE);
			if (line != tknbuf)
				memcpy(line, tknbuf, STRINGSIZE);
			tokenise(true); // and tokenise it (the result is in tknbuf)
			memset(inpbuf, 0, STRINGSIZE);
			tknbuf[strlen((char *)tknbuf)] = 0;
			tknbuf[strlen((char *)tknbuf) + 1] = 0;
			if (line != tknbuf)
				for (int k = 0; k < STRINGSIZE; k++)
				{ // the new line to the thread's buffer, the one that was in tknbuf back to it
					unsigned char c = line[k];
					line[k] = tknbuf[k];
					tknbuf[k] = c;
				}
			if (CurrentLinePtr)
				ttp = nextstmt; // save the globals used by commands
			ScrewUpTimer = 1000;
			ExecuteProgram(line); // execute the function's code
			ScrewUpTimer = savescrew;
			memcpy(line, savetkn, STRINGSIZE);
			if (CurrentLinePtr)
				nextstmt = ttp;
			return;
		}
#endif
		tokenise(true); // and tokenise it (the result is in tknbuf)
		memset(inpbuf, 0, STRINGSIZE);
		tknbuf[strlen((char *)tknbuf)] = 0;
		tknbuf[strlen((char *)tknbuf) + 1] = 0;
		if (CurrentLinePtr)
			ttp = nextstmt; // save the globals used by commands
		ScrewUpTimer = 1000;
		ExecuteProgram(tknbuf); // execute the function's code
		ScrewUpTimer = 0;
		// g_TempMemoryIsChanged = true;                                     // signal that temporary memory should be checked
		if (CurrentLinePtr)
			nextstmt = ttp;
		return;
	}
	else
	{
#ifdef LOADER
		unsigned char *run = ExecuteRunApp(rp);
		if (run)
		{
			THREAD_MAIN_ONLY(); // (RUN's: cmd_run)
			do_run(run, false);
			return;
		}
#endif
		// the RUN token, then the text after the word (fixed offsets assumed "RUN" and one space:
		// a bare RUN had strlen - 4 = (size_t)-1 bytes moved)
		unsigned short tkn = GetCommandValue((unsigned char *)"RUN");
		tknbuf[0] = (tkn & 0x7f) + C_BASETOKEN;
		tknbuf[1] = (tkn >> 7) + C_BASETOKEN; // tokens can be 14-bit
		strcpy((char *)tknbuf + 2, (char *)rp);
		// this line is not tokenised, and tokenise() is what closes a string left open at the end of a
		// line: the evaluator's string constant needs the closing quote (it copied from NULL - issue #117)
		int quotes = 0;
		for (unsigned char *q = tknbuf + 2; *q; q++)
			quotes += (*q == '"');
		if (quotes & 1)
			strcat((char *)tknbuf, "\""); // (the RUN token's two bytes are never 0)
		tknbuf[strlen((char *)tknbuf) + 1] = 0;
		if (CurrentlyPlaying != P_NOTHING)
			CloseAudio(1);
		longjmp(jmprun, 1);
	}
}
/** @endcond */

void cmd_execute(void)
{
	execute((char *)cmdline);
}
