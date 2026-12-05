/***********************************************************************************************************************
PicoMite MMBasic

CFunction.c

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
/*
 * CFunctions.c
 *
 *  Created on: 3 Jul 2020
 *      Author: peter
 */
#include "MMBasic_Includes.h"
#include "Hardware_Includes.h"
#ifdef rp2350
#include "core/tcc/tcc_picomite.h" /* C CSUBs */
#endif
#include "core/elf/elf_picomite.h"
// Vector to CFunction static RAM

// Vector to CFunction routine called every mSec
unsigned int CFuncmSec = (unsigned int)NULL;
extern volatile uint64_t uSecTimer;
extern volatile uint64_t FastTimer;
// extern TIM_HandleTypeDef htim2;
extern uint32_t ticks_per_microsecond;
void CallExecuteProgram(char *p);
void CallCFuncmSec(void);
extern const void *const CallTable[];
extern void routinechecksExternal(void);
// Vector to CFunction routine called every command (ie, from the BASIC interrupt checker)
unsigned int CFuncInt1 = (unsigned int)NULL;
// Vector to CFunction routine called by the interrupt 2 handler
unsigned int CFuncInt2 = (unsigned int)NULL;
unsigned int CFuncInt3 = (unsigned int)NULL;
unsigned int CFuncInt4 = (unsigned int)NULL;
unsigned int CFuncAudio = (unsigned int)NULL;
// static uint64_t timer(void){ return time_us_64();}
// static int64_t PinReadFunc(int a){return gpio_get(PinDef[a].GPno);}

// used by CallCFunction() below to find a CFunction or CSub in program flash or the library
unsigned int *FindCFunction(unsigned int *p, unsigned char *CmdPtr, unsigned char *offset)
{
    while (*p != 0xffffffff)
    {
        // if(*p++ == (unsigned int)(CmdPtr-ProgMemory)) return p;
        if (*p++ == (unsigned int)(CmdPtr - offset))
            return p;
        p += (*p + 4) / sizeof(unsigned int);
    }
    return p;
}

long long int MIPS16 CallCFunction(unsigned char *CmdPtr, unsigned char *ArgList, unsigned char *DefP, unsigned char *CallersLinePtr)
{
    // MAX_CSUB_ARGS slots: 16 on RP2350, 10 on RP2040 (see configuration.h -
    // each slot costs ~40 bytes of this frame, which lives on the core0 stack).
    void *arg[MAX_CSUB_ARGS] = {NULL};
    int typ[MAX_CSUB_ARGS] = {0};
    long long int ret, i64[MAX_CSUB_ARGS];
    MMFLOAT ff[MAX_CSUB_ARGS];
    unsigned char *pp;
    int i, type;
    uint32_t ii;
    unsigned int *p = (void *const)CallTable;
    MMFLOAT ftmp;
    //    if((uint32_t)p > 0x10000000)error("Internal error");
    // find the C code in flash
    if (*ArgList == '(')
        ArgList++;                                                         // and step over it
    p = FindCFunction((unsigned int *)CFunctionFlash, CmdPtr, ProgMemory); // search through the program flash looking for a match to the function being called
    if (*p == 0xffffffff && CFunctionLibrary != NULL)
        p = FindCFunction((unsigned int *)CFunctionLibrary, CmdPtr, LibMemory); // if unsuccessful search the library area
    if (*p == 0xffffffff)
        error("Internal fault 5(sorry)");

    // next, get the argument types (if specified)
    { // first copy the type list to a buffer and trim the following closing bracket (if there)
        char buf[MAXSTRLEN];
        unsigned char *p = (unsigned char *)buf;
        if (*DefP == '(')
            DefP++;
        while (*DefP && *DefP != ')' && *DefP != '\'')
            *p++ = *DefP++;
        *p = 0;
        p = (unsigned char *)buf;
        skipspace(p);
        CheckIfTypeSpecified(p, &i, true);
        if (i != DefaultType)
        {
            // if there is a type list get each entry
            getcsargs(&p, MAX_CSUB_ARGS * 2 - 1);
            for (i = 0; i < argc; i += 2)
            { // get each definition
                CheckIfTypeSpecified(argv[i], &typ[i / 2], false);
                typ[i / 2] &= ~T_IMPLIED;
            }
        }
    }

    // we have found the CFunction or CSub and the types on its command line
    CurrentLinePtr = CallersLinePtr; // report errors at the caller
    if (*ArgList != ')')
    {
        getcsargs(&ArgList, MAX_CSUB_ARGS * 2 - 1); // expand the command line of the caller
        for (i = 0; i < argc; i += 2)
        {
            // if this is a straight variable we want to pass a pointer to its value in RAM
            if (isnamestartsym((uint8_t)*argv[i]) && (*skipvar(argv[i], false) == 0 || *skipvar(argv[i], false) == ')') && !(FindSubFun(argv[i], 1) >= 0 && strchr((const char *)argv[i], '(') != NULL))
            {
                arg[i / 2] = findvar(argv[i], V_FIND | V_EMPTY_OK /* | V_NOFIND_ERR */); // if the argument
                if (typ[i / 2] != 0 && !(TypeMask(VREC(g_VarIndex)->type) & typ[i / 2]))
                    error("Incompatible type");
            }
            else
            {
                // else it must be an expression of some sort
                // get the value based on the type specified in the definition
                switch (typ[i / 2])
                {
                case T_INT:
                    i64[i / 2] = getinteger(argv[i]);
                    arg[i / 2] = &i64[i / 2];
                    break;
                case T_NBR:
                    ftmp = getnumber(argv[i]);
                    ff[i / 2] = ftmp;
                    arg[i / 2] = &ff[i / 2];
                    break;
                case T_STR:
                    arg[i / 2] = GetTempStrMemory();
                    Mstrcpy(arg[i / 2], getstring(argv[i]));
                    break;
                default: // the type has not been specified (old style CFunction)
                    type = T_NOTYPE;
                    evaluate(argv[i], &ftmp, &i64[i / 2], &pp, &type, false);
                    ff[i / 2] = ftmp;
                    if (type & T_NBR)
                    {
                        arg[i / 2] = &ff[i / 2];
                    }
                    else if (type & T_INT)
                        arg[i / 2] = &i64[i / 2];
                    else
                    {
                        arg[i / 2] = GetTempStrMemory();
                        Mstrcpy(arg[i / 2], pp);
                    }
                    break;
                }
            }
        }
    }
    p++; // step over the size word

    // run the function in flash
    ii = *p++;
    if (ii == 3)
    {
        elf_picomite_csub_check((const uint32_t *)p);
#ifdef rp2350
        tcc_picomite_csub_check((const uint32_t *)p); // TinyCC CSUB image
#endif
    }
    p = (unsigned int *)((unsigned int)p | 0x1);
    // Run the CFunction. The cast's arity is the CALLER's business: AAPCS is
    // caller-cleanup, so a blob compiled to take fewer arguments reads the
    // registers it wants and ignores the extra stack words - which is why
    // raising MAX_CSUB_ARGS cannot break an already-compiled CSUB.
#if MAX_CSUB_ARGS == 16
    ret = ((long long int (*)(void *, void *, void *, void *, void *, void *, void *, void *,
                              void *, void *, void *, void *, void *, void *, void *, void *))(p + ii))(
        arg[0], arg[1], arg[2], arg[3], arg[4], arg[5], arg[6], arg[7],
        arg[8], arg[9], arg[10], arg[11], arg[12], arg[13], arg[14], arg[15]);
#elif MAX_CSUB_ARGS == 10
    ret = ((long long int (*)(void *, void *, void *, void *, void *, void *, void *, void *, void *, void *))(p + ii))(
        arg[0], arg[1], arg[2], arg[3], arg[4], arg[5], arg[6], arg[7], arg[8], arg[9]);
#else
#error "MAX_CSUB_ARGS must be 10 or 16 - the call above spells its arguments out"
#endif

    return ret;
}
// If the CFuncmSec vector is set then call the CFunction
void CallCFuncmSec(void)
{
    typedef void func(void);
    func *f = (func *)(void *)CFuncmSec;
    f();
}

// save the interpreter state if re entering it
void CallExecuteProgram(char *p)
{
    unsigned char *nextstmtSaved = nextstmt;
    g_LocalIndex++;
#ifdef SUBPROFILE
    EnterLocalFrame();
#endif
    THREAD_HOLD_BEGIN(); // (no thread switch in the BASIC the CSUB runs: its own state is not a thread's, Thread.h)
    ExecuteProgram((unsigned char *)p);
    THREAD_HOLD_END();
    nextstmt = nextstmtSaved;
    g_LocalIndex--;
#ifdef SUBPROFILE
    LeaveLocalFrame();
#endif
    g_TempMemoryIsChanged = true; // signal that temporary memory should be checked
}

// If the CFuncmInt1 vector is set then call the CFunction
void CallCFuncInt1(void)
{
    typedef void func(void);
    func *f = (func *)(void *)CFuncInt1;
    f();
}

// If the CFuncmInt2 vector is set then call the CFunction
void CallCFuncInt2(void)
{
    typedef void func(void);
    func *f = (func *)(void *)CFuncInt2;
    f();
}
void CallCFuncInt3(void)
{
    typedef void func(void);
    func *f = (func *)(void *)CFuncInt3;
    f();
}
void CallCFuncInt4(void)
{
    typedef void func(void);
    func *f = (func *)(void *)CFuncInt4;
    f();
}
