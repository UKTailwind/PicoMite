/* TTF.h: TrueType fonts (misc/TTF.c), only in the builds with the loader (CMakeLists.txt LOADER_VARIANTS) */
#ifndef TTF_H
#define TTF_H
#ifdef LOADER
/* Font i + 1 is a TrueType one: its entry in FontTable is a header (its cell: "0"'s width, the lines' height) with no
   characters after it. The functions below say 0, and do nothing, where they are not for a TrueType font. */
#define TTFONT(i) (FontTable[i][3] == 0)
int TTFLoad(unsigned char *p);              // LOAD FONT, p its arguments: 0 if they are for the .fnt loader (FileIO.c)
int FontArg(unsigned char *p);              // a font's number where a command takes one, or its name
int TTFSize(int font, unsigned char *size); // TEXT's size, or NULL, in pixels, for a font that is one
int TTFString(int x, int y, int fnt, int jh, int jv, int jo, int fc, int bc, char *s);  // GUIPrintString
int TTFSelect(int font, unsigned char *size);   // FONT
int TTFClose(unsigned char *cmd);           // FONT CLOSE
int TTFPut(char c);                         // DisplayPutC, in the current font
int TTFPrint(const char *s, int n);         // PRINT, in it: the screen and the serial console
int TTFTyping(int font);                    // the prompt's font for INPUT's typing, and back
int TTFInfo(unsigned char *ep);             // MM.INFO(TEXT WIDTH ...) and (TEXT FIT ...)
void TTFOff(int n);                         // font n closed, if it is one (the .fnt loader has a font for it)
void TTFBack(void);                         // the font table was made again: they go back in it
void TTFDrop(void);                         // every one gone, and the module
#define TTFSAVE_WORDS 24                    // SAVE CONTEXT's note of them (Commands.c): the fonts and the module are in the
void TTFSave(uint32_t *a);                  // PSRAM heap, whose map it saves and whose contents it does not
bool TTFSame(const uint32_t *a);            // LOAD CONTEXT, before the maps are put back: they are as they were (else gone)
void TTFGone(const uint32_t *a);            // and after, if they were not: the blocks they had then given back
#else
#define FontArg(p) ((int)getint(p, 1, FONT_TABLE_SIZE))
#define TTFDrop() ((void)0)
#endif
#endif
