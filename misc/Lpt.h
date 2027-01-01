/* Lpt.h: OPEN "LPT1:", a printer that a program writes to as it does to a file (Lpt.c). Only in builds with LOADER defined
   (CMakeLists.txt LOADER_VARIANTS): printer.app does the printing. */
#ifndef LPT_H
#define LPT_H
#ifdef LOADER
extern int LptFnbr;                                         // LPT1:'s file number, or 0
void LptOpen(char *name, char *mode, char *ffnbr);          // OPEN's: the string "LPT1:...", the mode's word, the file number
void LptClose(void);                                        // CLOSE's, for the file number LptFnbr
void LptListed(int fnbr, const char *name);                 // LIST ALL #fnbr's: the file, or NULL for the program in memory
void LptPut(char *s, int n);                                // what is written to LptFnbr: its tabs as OPTION TAB's spaces
#endif
#endif
