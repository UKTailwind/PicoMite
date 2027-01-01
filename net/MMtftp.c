/***********************************************************************************************************************
PicoMite MMBasic

MMtftp.c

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
#include "MMBasic_Includes.h"
#include "Hardware_Includes.h"
#include "lwip/apps/tftp_common.h"
#include "lwip/apps/tftp_server.h"
struct tftp_context ctx;
int tftp_fnbr;

// The TFTP callbacks run from the network poll, in the middle of whatever the
// interpreter is doing. A file error must go back to the client as a TFTP
// error: error() would longjmp out of lwIP, and stop a running program with
// an error it did not cause. So file errors do not abort here, and the
// foreground's drive selection, FSerror, MM.ERRNO and MM.ERRMSG$ are put back.
typedef struct
{
    int drive, abort, fserror, errnum;
    char msg[MAXERRMSG];
} tftp_guard_t;

static void __attribute__((noinline)) tftp_guard_enter(tftp_guard_t *g)
{
    g->drive = FatFSFileSystem;
    g->abort = OptionFileErrorAbort;
    g->fserror = FSerror;
    g->errnum = MMerrno;
    memcpy(g->msg, MMErrMsg, MAXERRMSG);
    OptionFileErrorAbort = 0;
    MMerrno = 0; // so a failure reports its own message, not the foreground's
    *MMErrMsg = 0;
}

static void __attribute__((noinline)) tftp_guard_leave(tftp_guard_t *g)
{
    FatFSFileSystem = g->drive;
    OptionFileErrorAbort = g->abort;
    FSerror = g->fserror;
    MMerrno = g->errnum;
    memcpy(MMErrMsg, g->msg, MAXERRMSG);
}

// A client's text on the console: up to n characters, a control character (an escape sequence's too) as a '.'. In pieces
// that end between two characters, as a TrueType font reads a UTF-8 one only whole
static void PrintClient(const char *s, int n)
{
    char t[64];
    int k = 0;
    for (;; s++)
    {
        int c = n-- > 0 ? (unsigned char)*s : 0;
        if (c == 0 || k == 63 || (k >= 60 && (c & 0xC0) != 0x80))
        {
            t[k] = 0;
            MMPrintString(t);
            k = 0;
        }
        if (c == 0)
            return;
        t[k++] = c < ' ' || c == 127 ? '.' : c;
    }
}

extern char filepath[HAS_USB_MSC ? 3 : 2][FF_MAX_LFN]; // (FileIO.c) each drive's current directory, "A:/..."

/* True when getfullfilename(), which BasicFileOpen() runs first, takes name on drive without an error. Its length
   tests, and those of splitfilepath() and fullpath() under it, call error() directly, not through ErrorThrow(), and
   from here that longjmps out of lwIP's receive callback: the packet never freed, the guard never undone, a running
   program stopped by an error it did not cause (issue #171). So the test is made here first.
   dir is the directory as fullpath() joins it, with its drive ("A:/games/data"): the root for "/name", "A:" and the
   name's directory for an absolute name, otherwise the current directory and the name's. leaf is what follows the
   last '/'. getfullfilename() refuses when dir without its "A:", a '/' and leaf do not fit FF_MAX_LFN with their
   zero: dir + leaf > FF_MAX_LFN. That one test covers the others: with it the directory and the name are each
   under FF_MAX_LFN (splitfilepath()'s two, and fullpath()'s of the joined path), and fullpath()'s tests against
   STRINGSIZE cannot fail, the current directory being under FF_MAX_LFN too. The directory is measured before "."
   and ".." are resolved, which can only shorten it: a name that would fit only once they were resolved is refused
   as well. */
static bool tftp_path_fits(const char *name, int drive)
{
    int n = strlen(name), i = n > 0 ? n - 1 : 0, cur = strlen(filepath[drive]), dir;
    while (i > 0 && name[i] != '/')
        i--; // (as splitfilepath(): the directory is name's first i characters)
    int leaf = n - i - (i > 0 || name[0] == '/');
    if (name[0] == '/')
        dir = i ? 2 + i : 3;
    else if (i == 0)
        dir = cur;
    else
        dir = cur + i + (filepath[drive][cur - 1] != '/');
    return dir + (leaf > 0 ? leaf : 1) <= FF_MAX_LFN; // (a name ending in '/': the directory alone must fit)
}

void *tftp_open(const char *fname, const char *fmode, u8_t write)
{
    // Take the drive from the name the client sent. getfullfilename() only
    // honours an "X:/" prefix while cmdline holds a command, and this runs from
    // the network poll whatever the interpreter is doing: after an error, EDIT
    // or XMODEM cmdline is NULL, and after a command with no arguments (CLS)
    // it is empty, so "B:/name" went to the current drive.
    const char *name = fname;
    int target = FatFSFileSystem;
    if (fname[0] && fname[1] == ':' && fname[2] == '/')
    {
        switch (mytoupper(fname[0]))
        {
        case 'A':
            target = 0;
            break;
        case 'B':
            target = 1;
            break;
#if HAS_USB_MSC
        case 'C':
            target = 2;
            break;
#endif
        default:
            return NULL;
        }
        name = fname + 2;
    }
    // Refuse what would raise an error directly rather than through
    // ErrorThrow(): no free file number (FindFreeFileNbr), or B: without an
    // SD card configured (InitSDCard).
    int fnbr = 0;
    for (int i = MAXOPENFILES; i >= 1 && fnbr == 0; i--)
        if (FileTable[i].com == 0)
            fnbr = i;
    if (fnbr == 0 || (target == 1 && !SDCardConfigured()))
        return NULL;
    /* What would raise error() directly is refused here, so that none runs from this callback (issue #171): a drive
       and nothing more ("Z:", drivecheck()'s "Invalid disk"), a path too long, and no memory for the file
       (GetMemory()'s). The client is told the file could not be opened; the console says why. */
    const char *why = NULL;
    if (fname[0] && fname[1] == ':' && fname[2] == 0)
        why = "Invalid disk";
    else if (!tftp_path_fits(name, target))
        why = "Pathname too long";
    else if (!FileOpenMemoryFits(target))
        why = "Not enough memory";
    else if (ContextOut)
        why = "Busy in EDIT FILE"; // (the file's memory could be where the program's variables go back)
    tftp_guard_t g;
    tftp_guard_enter(&g);
    void *handle = NULL;
    FatFSFileSystem = target;
    if (why == NULL && InitSDCard())
    {
        BYTE mode = write ? FA_WRITE | FA_CREATE_ALWAYS : FA_READ;
        if (!optionsuppressstatus)
        {
            MMPrintString(write ? "TFTP request to create " : "TFTP request to read ");
            MMPrintString(strcmp(fmode, "octet") == 0 ? "binary file : " : "ascii file : ");
            PrintClient(fname, STRINGSIZE);
            PRet();
        }
        // Select the drive again: InitSDCard() calls ErrorThrow(), which resets
        // FatFSFileSystem to the current drive.
        FatFSFileSystem = target;
        if (BasicFileOpen((char *)name, fnbr, mode))
        {
            tftp_fnbr = fnbr;
            handle = &tftp_fnbr;
        }
    }
    if (handle == NULL && !optionsuppressstatus)
    {
        MMPrintString("TFTP error: ");
        MMPrintString(why ? (char *)why : *MMErrMsg ? MMErrMsg : "cannot open the file");
        PRet();
    }
    tftp_guard_leave(&g);
    return handle;
}

uint8_t TftpDone = 0; // 1: all of the file is there; 2: tftp_error has closed it, and said so
void tftp_close(void *handle)
{
    int fnbr = *(int *)handle;
    if (TftpDone == 2)
    {
        TftpDone = 0;
        return;
    }
    tftp_guard_t g;
    tftp_guard_enter(&g);
    FileClose(fnbr);
    tftp_guard_leave(&g);
    if (!optionsuppressstatus)
        MMPrintString(TftpDone ? "TFTP transfer complete\r\n" : "TFTP error: the transfer was not finished\r\n");
    TftpDone = 0;
}
int tftp_read(void *handle, void *buf, int bytes)
{
    unsigned int n_read = 0;
    int fnbr = *(int *)handle;
    tftp_guard_t g;
    tftp_guard_enter(&g);
    int err = FileGetData(fnbr, buf, bytes, &n_read);
    tftp_guard_leave(&g);
    return err ? -1 : (int)n_read; // -1: the server sends an error and closes
}
int tftp_write(void *handle, struct pbuf *p)
{
    int fnbr = *(int *)handle;
    tftp_guard_t g;
    tftp_guard_enter(&g);
    FSerror = 0;
    for (struct pbuf *q = p; q && !FSerror; q = q->next) // (a block put together from IP fragments is a chain)
        FilePutData(q->payload, fnbr, q->len);
    int err = FSerror;
    tftp_guard_leave(&g);
    return err ? -1 : p->tot_len; // -1: the server sends an error and closes
}
void tftp_error(void *handle, int err, const char *msg, int size)
{
    int fnbr = *(int *)handle;
    tftp_guard_t g;
    tftp_guard_enter(&g);
    ForceFileClose(fnbr);
    tftp_guard_leave(&g);
    TftpDone = 2;
    MMPrintString("TFTP Error: ");
    PrintClient(msg, size); // (a zero at its end is only what it should have)
    PRet();
}
int cmd_tftp_server_init(void)
{
    ctx.open = tftp_open;
    ctx.close = tftp_close;
    ctx.error = tftp_error;
    ctx.write = tftp_write;
    ctx.read = tftp_read;
    tftp_init_server(&ctx);
    return 1;
}