/***********************************************************************************************************************
OPEN "LPT1:" (Peter, 28 Dec 2026; the Colour Maximite 2's Src/Lpt.c): a printer that a program writes to as it does to a
file. Whatever takes a file number prints on it: PRINT #n, and each listing that has one (LIST PINS #n, OPTION LIST #n...).

    OPEN "LPT1:[options]" FOR OUTPUT AS #n      options: words for printer.app, such as -ds for both sides of the paper
    CLOSE #n                                    printed now, or an error if it could not be

What is written goes to a text file, printout.txt, beside printer.app (apps/printer: it knows the printers and has the printer's
address), which CLOSE runs on it: the BASIC program waits until the printer has it all. Nothing is printed without CLOSE: a
program that ends or stops with LPT1: open leaves the text in the file, and so does a CLOSE that fails. The next OPEN starts
the file again.

printer.app is looked for in the folder printer of A:, then of B:, as tts.mod and sql.mod are in theirs.
***********************************************************************************************************************/
#include "MMBasic_Includes.h"
#include "Hardware_Includes.h"
#include "ff.h"
#include "Loader.h"
#include "Lpt.h"

#ifdef LOADER
extern int FatFSFileSystemSave;

int LptFnbr;                                                        // (ForceFileClose clears it)
static char lptdrive;                                               // printer.app's: 'A' or 'B'
static char lptoptions[100];                                        // OPEN's words for printer.app
static char lptlisted[61];                                          // the name of what LIST ALL listed on it first, or ""
static int lptcol, lptmore, lptextra;                               // LptPut's: the column, a UTF-8 character's bytes to come, and all after its first

#define LPT_NAMES 32                                                // room for either file's name
static char *lptname(char *s, const char *name)
{
    snprintf(s, LPT_NAMES, "%c:/printer/%s", lptdrive, name);
    return s;
}

// OPEN "LPT1:..." FOR OUTPUT AS #n: name the string, ffnbr the last argument
void LptOpen(char *name, char *mode, char *ffnbr)
{
    char s[LPT_NAMES];
    int fnbr;
    THREAD_MAIN_ONLY();                                             // (as RUN of a loadable program, which CLOSE does)
    if (*ffnbr == '#')
        ffnbr++;
    fnbr = getint((unsigned char *)ffnbr, 1, MAXOPENFILES);         // (first: a FUNCTION in it can open LPT1: itself)
    if (!str_equal((unsigned char *)mode, (unsigned char *)"OUTPUT"))
        error("LPT1: is for OUTPUT");
    if (LptFnbr)
        error("LPT1: is already open");
    name += 5;
    if (strlen(name) >= sizeof(lptoptions))
        error("Too many options");
    lptdrive = 'A';                                                 // (now, not after the program has written it all)
    if (ExistsFile(lptname(s, "printer.app")) != 1)
    {
        lptdrive = 'B';
        if (!SDCardConfigured() || ExistsFile(lptname(s, "printer.app")) != 1)
            error("LPT1: needs printer.app in A:/printer or B:/printer");
    }
    FatFSFileSystemSave = FatFSFileSystem;
    if (!BasicFileOpen(lptname(s, "printout.txt"), fnbr, FA_WRITE | FA_CREATE_ALWAYS))
        return;
    strcpy(lptoptions, name);
    lptlisted[0] = 0;
    lptcol = lptmore = 0;
    LptFnbr = fnbr;
}

// What is written to LPT1:'s file number (FilePutData and FilePutChar). A tab, as PRINT's comma is, goes in as the spaces that
// the screen shows for it, up to OPTION TAB's next column: printer.app takes a tab to the next fourth column, whatever the
// option is (a user's report, 1 Jan 2027). A UTF-8 character is one column, as it is on the paper. Each of its bytes is
// counted as it comes, and all but one taken off at the last: a Latin-1 letter that only looks like a first byte stays right
void LptPut(char *s, int n)
{
    int i, k = 0;                                                   // (s[k] on is still to be written)
    for (i = 0; i < n; i++)
    {
        unsigned char c = s[i];
        if (c == '\t')
        {
            int t = Option.Tab - lptcol % Option.Tab;
            if (i > k)
                FilePutRaw(s + k, LptFnbr, i - k);
            FilePutRaw("        ", LptFnbr, t);                     // (OPTION TAB is 8 at the most)
            lptcol += t;
            lptmore = 0;
            k = i + 1;
        }
        else if (lptmore && (c & 0xC0) == 0x80)
        {
            lptcol++;
            if (--lptmore == 0)
                lptcol -= lptextra;
        }
        else
        {
            lptmore = lptextra = c < 0xC2 || c > 0xF4 ? 0 : c < 0xE0 ? 1 : c < 0xF0 ? 2 : 3;
            if (c == '\r' || c == '\n' || c == '\f')
                lptcol = 0;
            else if (c >= ' ' && c != 127)
                lptcol++;                                           // (printer.app leaves out the other control characters)
        }
    }
    if (n > k)
        FilePutRaw(s + k, LptFnbr, n - k);
}

// the name in a path
static const char *lptbase(const char *path)
{
    const char *p;
    for (p = path; *p; p++)
        if (*p == '/' || *p == '\\' || *p == ':')
            path = p + 1;
    return path;
}

// the name of the program in memory, or "" (as MM.INFO$(CURRENT))
static const char *lptprogram(void)
{
    if (ProgMemory[0] == T_NEWLINE && ProgMemory[T_NEWLINE_HDR] == '\'' && ProgMemory[T_NEWLINE_HDR + 1] == '#')
        return lptbase((char *)ProgMemory + T_NEWLINE_HDR + 2);
    return "";
}

// LIST ALL #fnbr has the file name, or the program in memory (NULL): on LPT1: the first one heads the pages
void LptListed(int fnbr, const char *name)
{
    if (fnbr && fnbr == LptFnbr && !lptlisted[0])
        snprintf(lptlisted, sizeof(lptlisted), "%s", name ? lptbase(name) : lptprogram());
}

// CLOSE of LPT1:'s file number. Its pages are headed with the name of what LIST ALL listed, or else the running program's
void LptClose(void)
{
    int fnbr = LptFnbr;
    char args[STRINGSIZE + sizeof(lptoptions)], app[LPT_NAMES], text[LPT_NAMES];
    const char *title = lptlisted;
    THREAD_MAIN_ONLY();
    lptname(app, "printer.app");
    lptname(text, "printout.txt");
    FileClose(fnbr);                                                // (LptFnbr is 0 now, an error or not)
    FileTable[fnbr].com = 0;
    if (FileSize(text) <= 0)
        return;
    if (!*title && CurrentLinePtr)
        title = lptprogram();
    snprintf(args, sizeof(args), "-q -t \"%.60s\" %s \"%s\"", *title ? title : "MMBasic", lptoptions, text);
    if (LoaderApp(app, args, 0) && !MMAbort)
        error("Not printed. The text is in $", text);
}
#endif
