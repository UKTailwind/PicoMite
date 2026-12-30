/***************************************************************************
PicoMite MMBasic

TTF.c

TrueType fonts for TEXT, FONT, PRINT and the GUI controls, as on the Colour Maximite 2 (its Src/TTF.c; Peter, 29 December 2026).
The module ttf.mod (apps/ttf: FreeType, and the drawing), in A:/ttf or else B:/ttf, is loaded by the first LOAD FONT of a TrueType
file and stays while there is such a font. The table between the two is loader/ttfmod.h. Only in the builds with the loader
(CMakeLists.txt LOADER_VARIANTS), and only with PSRAM.

    LOAD FONT file$ [, [#]font [, size [, smooth]]]    a .ttf file as font 2 to 5 or 8 to 16 (8 if not given), its lines size pixels
                                            high (20), its edges smooth (1) or sharp (0). A name with no path is looked for in the
                                            current folder, A:/ttf and B:/ttf
    FONT [#]font [, size]                   and in TEXT: 1 to 5 multiply the size the font was loaded with, 6 to 250 are pixels. A
                                            font's name can stand where its number does: it is loaded if it is not there, as the
                                            first free number from 10 on
    FONT CLOSE font | ALL                   its memory given back
    MM.INFO(TEXT WIDTH text$ [, font [, size]])
    MM.INFO(TEXT FIT text$, pixels [, font [, size]])   how many of its characters go in, up to the end of a word if one does

FontTable has a header for each (TTF.h), so whatever reads a font's cell from the table goes on working. The size that FONT set is
kept with the font and not in gui_font, whose low four bits are a scale of 1 to 15: threads and GUI controls that use one number
share its size.

Everything is in the PSRAM heap: the module, its heap and its stack, the files (one under two numbers once) and this file's own
record of them. SAVE CONTEXT, FILES in a program and CHAIN put the SRAM heap back as it was some time before; the module and what it
has worked out since would no longer agree. They leave the PSRAM's contents alone and put its map back: TTFSave, TTFSame, TTFGone.

On HDMI the module draws straight into the framebuffer. A panel's text is drawn in a block of memory, over what is read back from
the panel if its background is to show, and sent from there: whatever sort it is, it has a DrawBuffer.

Copyright 2026 Peter Mather. (The firmware's licence: see the other files.)
***************************************************************************/
#ifdef LOADER
#include <string.h>
#include <strings.h>
#include "MMBasic_Includes.h"
#include "Hardware_Includes.h"
#include "Loader.h"
#include "TTF.h"
#include "loader/ttfmod.h"

#define TTF_SIZE  20                            // a font's size if none is given
#define TTF_FIRST 10                            // the first number a font loaded by its name takes

extern volatile int ConsoleRedirect;
extern void getfullfilename(char *fname, char *q);
#ifndef PICOMITEVGA
void DrawBufferMEM(int x1, int y1, int x2, int y2, unsigned char *p);
void DrawBuffer222(int x1, int y1, int x2, int y2, unsigned char *p);
#endif

typedef struct
{
    char *data;                                 // the file's bytes, and after them its path; NULL: none
    uint32_t size;
    uint8_t px, now;                            // the size it was loaded with, and FONT's
    unsigned char hdr[4];                       // FontTable's
    unsigned char *under;                       // what it had there before: put back when this one is closed
} ttffont;
static struct ttfstate                          // in the PSRAM heap; NULL: no such font
{
    ttffont f[FONT_TABLE_SIZE];
    const ttfmod *mod;                          // the module's table
    uint32_t serial;                            // another number after each change of the blocks
    uint32_t last;                              // the letter that PRINT put last (0: none),
    struct place
    {
        int x, y, fc, bc, font, px;
        unsigned char *page;
    } was;                                      // and where it ended
    int down;                                   // TTFTyping's
} *T;

static const char *const ttfmodfiles[] = {"A:/ttf/ttf.mod", "B:/ttf/ttf.mod"};

#define CALL(P, f) ((P)LoaderOwnFn(LOADER_OWN_TTF, (const void *)(f)))   // (its arguments are plain values)

static int mine(int i) { return T != NULL && T->f[i].data != NULL && FontTable[i] == T->f[i].hdr; }

/*******************************************************************************************
 the fonts
*******************************************************************************************/

static void failed(int r)
{
    if (r < 0)
        error("$", CALL(const char *(*)(int), T->mod->why)(r));
}

static void newtext(ttfmod_text *t, int i, int px, const char *s, int n)
{
    memset(t, 0, sizeof(*t));
    t->font = i + 1;
    t->px = px;
    t->s = (const uint8_t *)s;
    t->n = n;
    t->room = 0x7FFFFFFF;
}

static void measure(ttfmod_text *t) { failed(CALL(int (*)(ttfmod_text *), T->mod->measure)(t)); }

static void setsize(int i, int px)              // font i + 1's size, and its cell in the table
{
    ttfmod_text t;
    ttffont *f = &T->f[i];
    newtext(&t, i, px, "0", 1);
    measure(&t);
    f->now = px;
    f->hdr[0] = t.w < 1 ? 1 : t.w > 255 ? 255 : t.w;
    f->hdr[1] = px;
    f->hdr[2] = ' ';
}

// the font that is selected may be another one now, or gone
static void refont(void) { SetFont(FontTable[gui_font >> 4] ? gui_font : Option.DefaultFont); }

// data's memory given back, unless a font has it
static void freefile(char *data)
{
    for (int k = 0; k < FONT_TABLE_SIZE; k++)
        if (T->f[k].data == data)
            return;
    FreeMemory((void *)data);
}

static void drop(int i)
{
    ttffont *f = &T->f[i];
    char *data = f->data;
    if (data == NULL)
        return;
    CALL(void (*)(int), T->mod->close)(i + 1);
    if (FontTable[i] == f->hdr)
        FontTable[i] = f->under;
    f->data = NULL;
    freefile(data);
    T->last = 0;
    T->serial = time_us_32() | 1;
}

void TTFDrop(void)
{
    if (T == NULL)
        return;
    for (int i = 0; i < FONT_TABLE_SIZE; i++)
        drop(i);
    FreeMemory((void *)T);
    T = NULL;
    LoaderOwnDrop(LOADER_OWN_TTF);
    refont();
}

// after a font has gone: the module too if it was the last
static void tidy(void)
{
    for (int i = 0; i < FONT_TABLE_SIZE; i++)
        if (T->f[i].data)
        {
            refont();
            return;
        }
    TTFDrop();
}

void TTFOff(int n)
{
    if (!mine(n - 1))
        return;
    drop(n - 1);
    tidy();
}

// the table has been made again (PrepareProgram, which each line at the prompt runs too)
void TTFBack(void)
{
    if (T)
        for (int i = 0; i < FONT_TABLE_SIZE; i++)
            if (T->f[i].data && FontTable[i] != T->f[i].hdr)
            {
                T->f[i].under = FontTable[i];
                FontTable[i] = T->f[i].hdr;
            }
}

/* SAVE CONTEXT's note: the serial number, then the blocks there are, 0 after the last. The map that LOAD CONTEXT puts back has
   them as used. If no font has been loaded or closed since, all is still there; else those there are now are dropped before the map
   changes under them, and the note's are given back after it. */
void TTFSave(uint32_t *a)
{
    memset(a, 0, TTFSAVE_WORDS * 4);
    if (T == NULL)
        return;
    *a++ = T->serial;
    *a++ = (uint32_t)T;
    a = LoaderOwnBlocks(LOADER_OWN_TTF, a);
    for (int i = 0, k; i < FONT_TABLE_SIZE; i++)
    {
        for (k = 0; T->f[k].data != T->f[i].data; k++)
            ;
        if (k == i && T->f[i].data)             // (a file under two numbers once)
            *a++ = (uint32_t)T->f[i].data;
    }
}
bool TTFSame(const uint32_t *a)
{
    if ((T ? T->serial : 0) == a[0])
        return true;
    TTFDrop();
    return false;
}
void TTFGone(const uint32_t *a)
{
    if (a[0])
        while (*++a)
            FreeMemory((void *)*a);
}

static void need(void)
{
    const ttfmod *mod;
    if (T)
        return;
    if (!PSRAMsize)
        error("TrueType fonts need PSRAM");
    mod = LoaderOwnLoad(LOADER_OWN_TTF, ttfmodfiles, 0, TTFMOD_VERSION, NULL);
    if ((T = GetPSMemoryNull(sizeof(*T))) == NULL)
    {
        LoaderOwnDrop(LOADER_OWN_TTF);
        error("Not enough memory");
    }
    T->mod = mod;
}

// where a name's last part starts, and how long it is without .ttf
static int stem(const char *s, const char **at)
{
    const char *p;
    int n;
    for (p = s; *p; p++)
        if (*p == '/' || *p == '\\' || *p == ':')
            s = p + 1;
    n = p - s;
    if (n > 4 && !strcasecmp(p - 4, ".ttf"))
        n -= 4;
    *at = s;
    return n;
}

// path (STRINGSIZE) = the TrueType file that name is: 0 if there is none
static int findfile(const char *name, char *path)
{
    static const char dir[3][8] = {"", "A:/ttf/", "B:/ttf/"};
    const char *a;
    int bare;
    stem(name, &a);
    bare = a == name;
    if (strlen(name) > STRINGSIZE - 12)
        return 0;
    for (int d = 0; d < (bare ? 3 : 1); d++)
    {
        strcpy(path, dir[d]);
        strcat(path, name);
        AppendDefaultExtension(path, ".ttf");
        if (ExistsFile(path) == 1)
            return 1;
    }
    return 0;
}

// the file at path as font i + 1
static void load(char *path, int i, int px, int smooth)
{
    int f, r, n, fs = FatFSFileSystem;
    uint32_t size;
    char *data = NULL, *full;
    ttffont *t;
    need();
    if (i < 1 || i == 5 || i == 6)
        failed(TTFMOD_FIXED);
    if (i == PromptFont >> 4 || i == Option.DefaultFont >> 4)
        failed(TTFMOD_PROMPTS);
    full = GetTempMemory(FF_MAX_LFN + 2);
    getfullfilename(path, full + 1);            // (which sets the drive)
    full[0] = 'A' + FatFSFileSystem;
    FatFSFileSystem = fs;
    n = strlen(full) + 1;
    f = FindFreeFileNbr();
    FatFSFileSystemSave = fs;
    if (!BasicFileOpen(path, f, FA_READ))
    {                                           // (OPTION FILE ERROR CONTINUE)
        tidy();
        return;
    }
    size = filesource[f] == FATFSFILE ? f_size(FileTable[f].fptr) : lfs_file_size(&lfs, FileTable[f].lfsptr);
    for (int j = 0; j < FONT_TABLE_SIZE; j++)
        if (T->f[j].data && T->f[j].size == size && !strcasecmp(T->f[j].data + size, full))
            data = T->f[j].data;
    r = TTFMOD_MEMORY;
    if (data == NULL && (data = GetPSMemoryNull(size + n)) != NULL)
    {
        memcpy(data + size, full, n);
        if (!LoaderGet(f, data, size))
            r = TTFMOD_READ;
    }
    ForceFileClose(f);
    if (r != TTFMOD_READ && data)
        r = CALL(int (*)(int, const uint8_t *, uint32_t, int), T->mod->open)(i + 1, (const uint8_t *)data, size, smooth);
    if (r)
    {                                           // (the font it had before stays)
        char *msg = GetTempStrMemory();
        strcpy(msg, CALL(const char *(*)(int), T->mod->why)(r));    // (the module may be about to go)
        if (data)
            freefile(data);
        tidy();
        error("$", msg);
    }
    t = &T->f[i];
    full = t->data;
    if (full == NULL)
    {
        if (i == LOADFONT_NBR - 1)
            LoadedFontFree();                   // (a .fnt file's font there)
        t->under = FontTable[i];
        FontTable[i] = t->hdr;
    }
    t->data = data;
    if (full)
        freefile(full);
    t->size = size;
    t->px = px;
    T->last = 0;
    T->serial = time_us_32() | 1;
    setsize(i, px);
    refont();
}

/* A .fnt file's font has no arguments after its name, and is font 8 (FileIO.c's LoadFont). A name with arguments is a TrueType one's,
   and one with .ttf, or with no extension if there is no .fnt of that name, if there is that file. */
int TTFLoad(unsigned char *p)
{
    char *path = GetTempStrMemory(), *name;
    int n = LOADFONT_NBR, px = TTF_SIZE, smooth = 1;
    getcsargs(&p, 7);
    if (!(argc & 1))
        StandardError(2);
    name = (char *)getCstring(argv[0]);
    if (argc == 1)
    {
        const char *a;
        if (strlen(name) < STRINGSIZE - 4)
            strcpy(path, name);
        AppendDefaultExtension(path, ".fnt");
        if (stem(path, &a) == (int)strlen(a) && ExistsFile(path) == 1)
            return 0;
    }
    if (!findfile(name, path))
    {
        if (argc == 1)
            return 0;                           // (the .fnt loader has the error)
        error("Cannot find the font $", name);
    }
    if (argc > 1 && *argv[2])
        n = getint(argv[2] + (*argv[2] == '#'), 1, FONT_TABLE_SIZE);
    if (argc > 3 && *argv[4])
        px = getint(argv[4], TTFMOD_MINPX, TTFMOD_MAXPX);
    if (argc > 5)
        smooth = getint(argv[6], 0, 1);
    load(path, n - 1, px, smooth);
    return 1;
}

// the number of the font named s, loaded if it is not there
static int named(char *s, int toload)
{
    const char *a, *b;
    int i, n = stem(s, &a);
    char *path;
    for (i = 0; i < FONT_TABLE_SIZE; i++)
        if (mine(i) && stem(T->f[i].data + T->f[i].size, &b) == n && !strncasecmp(a, b, n))
            return i + 1;
    path = GetTempStrMemory();
    if (!toload || n == 0 || !findfile(s, path))
        error("Cannot find the font $", s);
    for (i = TTF_FIRST - 1; i < FONT_TABLE_SIZE && FontTable[i]; i++)
        ;
    if (i == FONT_TABLE_SIZE)
        error("No free font number for $", s);
    load(path, i, TTF_SIZE, 1);
    return i + 1;
}

static int fontarg(unsigned char *p, int toload)
{
    MMFLOAT f;
    long long int n;
    unsigned char *s;
    int t = T_NOTYPE;
    if (*p == '#')
        p++;
    evaluate(p, &f, &n, &s, &t, false);
    if (t & T_STR)
    {
        char *c = GetTempStrMemory();
        memcpy(c, s + 1, *s);
        return named(c, toload);
    }
    if (t & T_NBR)
        n = (int)(f + 0.5);
    if (n < 1 || n > FONT_TABLE_SIZE)
        StandardErrorParam3(26, (int)n, 1, FONT_TABLE_SIZE);
    return (int)n;
}
int FontArg(unsigned char *p) { return fontarg(p, 1); }

// a size as FONT and TEXT take it, for font i + 1; with none given it is FONT's for the current font (if it is asked to be), and
// for another the size it was loaded with
static int sizearg(int i, unsigned char *p, int current)
{
    int k;
    if (p == NULL || *p == 0)
        return current && gui_font >> 4 == i ? T->f[i].now : T->f[i].px;
    k = getint(p, 1, TTFMOD_MAXPX);
    if (k < TTFMOD_MINPX)
        k *= T->f[i].px;
    if (k > TTFMOD_MAXPX)
        StandardErrorParam3(26, k, 1, TTFMOD_MAXPX);
    return k;
}

int TTFSize(int font, unsigned char *size) { return sizearg(font - 1, size, 1); }

int TTFSelect(int font, unsigned char *size)
{
    int i = font - 1;
    if (!mine(i))
        return 0;
    if (!CurrentLinePtr)
        failed(TTFMOD_ATPROMPT);
    setsize(i, sizearg(i, size, 0));
    SetFont((i << 4) | 1);
    return 1;
}

int TTFClose(unsigned char *cmd)
{
    unsigned char *p = checkstring(cmd, (unsigned char *)"CLOSE");
    int n;
    if (p == NULL || (*p != '#' && *p != '"' && !isalnum(*p) && !issymbol(*p)))
        return 0;                               // (CLOSE%, CLOSE(1): a variable's name)
    if (checkstring(p, (unsigned char *)"ALL"))
    {
        TTFDrop();
        return 1;
    }
    n = fontarg(p, 0);
    if (!mine(n - 1))
        error("Invalid font #%", n);
    TTFOff(n);
    return 1;
}

/*******************************************************************************************
 the drawing
*******************************************************************************************/

static void modecolours(int *fc, int *bc)       // PRINT @'s mode, as GUIPrintChar has it
{
    int s = *bc;
    if (PrintPixelMode == 1)
        *bc = -1;
    if (PrintPixelMode == 2)
    {
        *bc = *fc;
        *fc = s;
    }
    if (PrintPixelMode == 5)
    {
        *fc = s;
        *bc = -1;
    }
}

// text t (its place, font and letters) on what is being written to: t->x and y are where it ends, after
static void draw(ttfmod_text *t, int fc, int bc)
{
    int r;
#define FARAWAY 0x100000                        // (far off the page: no sum of these runs over)
    t->x = t->x > FARAWAY ? FARAWAY : t->x < -FARAWAY ? -FARAWAY : t->x;
    t->y = t->y > FARAWAY ? FARAWAY : t->y < -FARAWAY ? -FARAWAY : t->y;
    t->fill = bc != -1;
#ifdef PICOMITEVGA
    t->page = WriteBuf;
    t->width = HRes;
    t->height = VRes;
    // a layer: an edge is not mixed with the colour that is clear
    t->keyed = WriteBuf != DisplayBuf && (WriteBuf == LayerBuf || WriteBuf == SecondLayer);
    if (DISPLAY_TYPE == SCREENMODE1)
    {                                           // (as DrawBitmap2: black on a colour is its clear pixels)
        t->depth = 1;
        t->pitch = HRes >> 3;
        t->fc = fc != 0;
        t->bc = !t->fc && bc > 0;
    }
    else if (DISPLAY_TYPE == SCREENMODE4)
    {
        t->depth = 15;
        t->pitch = HRes * 2;
        t->fc = RGB555(fc);
        t->bc = RGB555(bc);
        t->key = RGBtransparent;
    }
    else if (DISPLAY_TYPE == SCREENMODE5)
    {
        t->depth = 8;
        t->pitch = HRes;
        t->fc = RGB332(fc);
        t->bc = RGB332(bc);
        t->key = WriteBuf == LayerBuf ? transparent : transparents;
    }
    else
    {
        t->depth = 4;
        t->pitch = HRes >> 1;
        t->fc = RGB121(fc);
        t->bc = RGB121(bc);
    }
    r = CALL(int (*)(ttfmod_text *), T->mod->draw)(t);
#else
    int x1, y1, w, h, canread = (void *)ReadBuffer != (void *)DisplayNotSet;
    unsigned char *b = NULL;
    t->shows = DrawBuffer == DrawBufferMEM332 ? 8 : DrawBuffer == DrawBuffer222 ? 6
             : DrawBuffer == DrawBuffer16 || DrawBuffer == DrawBufferMEM ? 1 : 0;
    if (!canread && bc == -1)                   // (as DrawBitmapSPI)
    {
        t->fill = 1;
        bc = 0;
    }
    t->fc = fc;
    t->bc = bc;
    t->over = canread;                          // (the letters' edges past the text's box too, on what is there)
    r = CALL(int (*)(ttfmod_text *), T->mod->box)(t);
    failed(r);
    x1 = t->bx < 0 ? 0 : t->bx;
    y1 = t->by < 0 ? 0 : t->by;
    w = (t->bx + t->bw > HRes ? HRes : t->bx + t->bw) - x1;
    h = (t->by + t->bh > VRes ? VRes : t->by + t->bh) - y1;
    if (w <= 0 || h <= 0)
        w = h = 0;
    else
    {
        if ((b = GetMemoryNull(w * h * 3)) == NULL)
            StandardErrorParam(48, w * h * 3);
        if (t->over || !t->fill)
            ReadBuffer(x1, y1, x1 + w - 1, y1 + h - 1, b);
    }
    t->page = b;
    t->width = w;
    t->height = h;
    t->pitch = w * 3;
    t->depth = 24;
    t->x -= x1;
    t->y -= y1;
    r = CALL(int (*)(ttfmod_text *), T->mod->draw)(t);
    t->x += x1;
    t->y += y1;
    if (b)
    {
        if (r == 0)
            DrawBuffer(x1, y1, x1 + w - 1, y1 + h - 1, b);
        FreeMemory(b);
    }
#endif
    failed(r);
}

/* A GUI control's text, or TEXT's: fnt is as gui_font, with the size in pixels over it (cmd_text's TTFSize), or 0 for FONT's.
   (0xFF in a control's is a FORMATBOX's mark that the next character is dim) */
int TTFString(int x, int y, int fnt, int jh, int jv, int jo, int fc, int bc, char *s)
{
    int i = (fnt >> 4) & 15;
    ttfmod_text t;
    if (!mine(i))
        return 0;
    newtext(&t, i, fnt >> 8 ? fnt >> 8 : T->f[i].now, s, strlen(s));
    t.marks = !(fnt >> 8);
    t.x = x;
    t.y = y;
    t.h = jh;                                   // (ttfmod.h's values are these)
    t.v = jv;
    t.turn = jo;
    T->last = 0;
    draw(&t, fc, bc);
    CurrentX = t.x;
    CurrentY = t.y;
    return 1;
}

/*******************************************************************************************
 the console's output: PRINT
*******************************************************************************************/

/* n characters, none of them a control one, at the print position: a new line before each that would go over the right-hand edge.
   Each text goes on from the letter before it if that ended here, in the same font and colours: kerned to it, and with what it put
   past its end (an italic f) drawn again over this one's background */
static void put(const char *s, int n)
{
    struct place p;
    ttfmod_text t;
    memset(&p, 0, sizeof(p));
    p.font = gui_font >> 4;
    p.px = T->f[p.font].now;
    p.fc = gui_fcolour;
    p.bc = gui_bcolour;
    p.page = WriteBuf;
    modecolours(&p.fc, &p.bc);
    while (n > 0)
    {
        p.x = CurrentX;
        p.y = CurrentY;
        newtext(&t, p.font, p.px, s, n > 255 ? 255 : n);
        if (memcmp(&p, &T->was, sizeof(p)) == 0)
            t.before = T->last;
        t.room = HRes - p.x;
        measure(&t);
        if (t.fit == 0)
        {
            if (p.x > 0)
            {
                DisplayPutC('\r');
                DisplayPutC('\n');
                continue;
            }
            t.fit = 1;                          // (a screen narrower than the letter: it is cut)
            while (t.fit < t.n && (s[t.fit] & 0xC0) == 0x80)
                t.fit++;
        }
        t.n = t.fit;
        t.x = p.x;
        t.y = p.y;
        draw(&t, p.fc, p.bc);
        CurrentX = p.x = t.x;
        s += t.n;
        n -= t.n;
        T->last = t.last;
        T->was = p;
    }
}

int TTFPut(char c)
{
    if (!mine(gui_font >> 4))
        return 0;
    if (c == '\t')
    {                                           // PRINT's comma: stops eight widths of "0" apart, so that columns line up
        int fc = gui_fcolour, bc = gui_bcolour, stop = gui_font_width * 8, x = (CurrentX / stop + 1) * stop;
        modecolours(&fc, &bc);
        if (bc != -1 && CurrentX < HRes)
            DrawRectangle(CurrentX, CurrentY, (x > HRes ? HRes : x) - 1, CurrentY + gui_font_height - 1, bc);
        CurrentX = x;
        T->last = 0;
        return 1;
    }
    if (c == '\r' || c == '\n' || c == '\b')
    {
        T->last = 0;
        return 0;
    }
    put(&c, 1);
    return 1;
}

int TTFPrint(const char *s, int n)
{
    int i, k;
    if (ConsoleRedirect || !(OptionConsole & 2) || !Option.DISPLAY_CONSOLE || !mine(gui_font >> 4))
        return 0;
    for (i = 0; i < n;)
    {
        for (k = i; k < n && (unsigned char)s[k] >= ' '; k++)
            ;
        if (k > i)
            put(s + i, k - i);
        if (k < n)
            DisplayPutC(s[k++]);
        i = k;
    }
    for (i = 0; i < n; i++)
    {                                           // (as putConsole and MMputchar)
        if (OptionConsole & 1)
            SerialConsolePutC(s[i], i == n - 1);
        if (isprint((unsigned char)s[i]))
            MMCharPos++;
        if (s[i] == '\r')
            MMCharPos = 1;
    }
    return 1;
}

/* INPUT and LINE INPUT: what is typed is in the prompt's font, as rubbing out steps back by one width for every letter. font 0: that
   font from here on, its letters down towards the line's foot; the current one is returned, to be given back when the line is in (0:
   it is not a TrueType one) */
int TTFTyping(int font)
{
    int h = gui_font_height;
    if (!font)
    {
        if (!Option.DISPLAY_CONSOLE || !mine(gui_font >> 4))
            return 0;
        font = gui_font;
        SetFont(PromptFont);
        h -= gui_font_height;
        T->down = h > 0 ? h * 3 / 4 : 0;
        CurrentY += T->down;
    }
    else if (!mine(font >> 4))                  // (a thread closed it meanwhile)
        return 0;
    else
    {
        SetFont(font);
        h = EchoOption ? gui_font_height - T->down - h : -T->down;      // (the new line went down by the prompt's font's height)
        if (h > 0 || !EchoOption)
            CurrentY += h;
    }
    h = CurrentY + gui_font_height - (VRes - VRes * OptionVResreserved / 100);
    if (h > 0)
    {
        ScrollDisplay(h);
        CurrentY -= h;
    }
    return font;
}

/*******************************************************************************************
 MM.INFO(TEXT WIDTH ...) and MM.INFO(TEXT FIT ...), of a built-in font too: 1 if ep is one of them
*******************************************************************************************/
int TTFInfo(unsigned char *ep)
{
    int fit = 0, i, n, room = 0x7FFFFFFF, w, k;
    char *s;
    unsigned char *tp, *size;
    if ((tp = checkstring(ep, (unsigned char *)"TEXT WIDTH")) == NULL)
    {
        if ((tp = checkstring(ep, (unsigned char *)"TEXT FIT")) == NULL)
            return 0;
        fit = 2;
    }
    getcsargs(&tp, 7);
    if (!(argc & 1) || argc < 1 + fit || argc > 5 + fit)
        StandardError(2);
    s = (char *)getstringkept(argv, argc, 0);
    n = *(unsigned char *)s++;
    if (fit)
        room = getinteger(argv[2]);
    i = (argc > 2 + fit && *argv[2 + fit] ? FontArg(argv[2 + fit]) : (gui_font >> 4) + 1) - 1;
    if (FontTable[i] == NULL)
        error("Invalid font #%", i + 1);
    size = argc > 4 + fit && *argv[4 + fit] ? argv[4 + fit] : NULL;
    if (mine(i))
    {
        ttfmod_text t;
        newtext(&t, i, sizearg(i, size, 1), s, n);
        t.room = room;
        measure(&t);
        w = t.w;
        k = t.fit;
    }
    else
    {
        int cell = FontTable[i][0] * (size ? getint(size, 1, 15) : gui_font & 15);
        w = n * cell;
        k = room < 0 ? 0 : cell == 0 || room / cell > n ? n : room / cell;
    }
    if (fit && k < n)
    {                                           // up to a word's end, with the space after it; if the first word is too long,
        int e = s[k] == ' ' ? k + 1 : k;        // what goes in
        while (e > 0 && s[e - 1] != ' ')
            e--;
        if (e)
            k = e;
    }
    iret = fit ? k : w;
    targ = T_INT;
    return 1;
}
#endif
