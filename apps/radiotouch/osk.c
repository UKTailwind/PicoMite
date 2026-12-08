/* osk.c: radiotouch.app's on-screen keyboard. MIT License, as pmimg.h.

   The firmware's own on-screen keyboard (graphics/GUI.c, OPTION SCREEN KEYBOARD) is drawn by the firmware in its
   own strip of the screen and cannot be reached from a loadable program, so this is that keyboard built into the
   program (Peter, 8 December 2026: "built into the app but optimise the keyboard for the smaller resolution, square
   outlines with a single thickness separator"). It keeps the firmware's grid, 12 keys across and 4 rows, and its
   pages: the letters, the figures and signs (the firmware's Sym), each with its shifted page, the same characters on
   the same keys. What is changed for a screen 320 pixels wide:

     - the keys are squares that share their outlines, one pixel thick, with no gaps and no round corners, so each
       is as large as the grid allows: 26 x 21 pixels on 320 x 240;
     - the bottom row has only what a line of text needs: the figures' key, Cancel, a space bar five keys wide, and
       the colon, hyphen and full stop (a time, an address) in place of Fn, Ctl, Tab and the arrows;
     - the key the firmware has for Del clears the line (Clr).

   Sh is a latch for one character, as the firmware's is without its multi-touch flag; the figures' key stays until
   it is pressed again. A key acts when the touch leaves it, and not at all if the touch has slid off it. */
#include <string.h>
#include "screen.h"
#include "osk.h"

#define COLS 12
#define ROWS 4
#define K_SHIFT (-1)
#define K_SYM   (-2)

/* the three rows of characters of each page, 11 to a row: the twelfth key is Bsp, Ent, Clr; the third row's first
   is Sh, and its ten characters follow */
static const char *const page[4][3] = {
    { "qwertyuiop\"", "asdfghjkl;'",   "zxcvbnm,./" },             /* letters */
    { "QWERTYUIOP\"", "ASDFGHJKL:'",   "ZXCVBNM<>?" },             /* letters, shifted */
    { "1234567890-",  "`=[]\\\"',./+", "!@#$%^&*()" },             /* figures and signs */
    { "!@#$%^&*()_",  "~+{}|:\"<>?=",  "!@#$%^&*()" } };           /* figures and signs, shifted */

static int ox, oy, ow, oh, sym, shift, pressed = -1;

/* the key that cell (row, col) belongs to: its first cell's column, how many cells wide, its code and its caption */
static int key_at(int row, int col, int *first, int *span, char cap[8]) {
    const char *const *p = page[sym * 2 + shift];
    int code;
    *first = col, *span = 1;
    cap[1] = 0;
    if(row < 2) {
        if(col == 11) { strcpy(cap, row == 0 ? "Bsp" : "Ent"); return row == 0 ? 8 : 13; }
        code = (unsigned char)p[row][col];
    } else if(row == 2) {
        if(col == 0) { strcpy(cap, "Sh"); return K_SHIFT; }
        if(col == 11) { strcpy(cap, "Clr"); return OSK_CLEAR; }
        code = (unsigned char)p[2][col - 1];
    } else {
        if(col < 2) { *first = 0, *span = 2; strcpy(cap, sym ? "abc" : "123"); return K_SYM; }
        if(col < 4) { *first = 2, *span = 2; strcpy(cap, "Cancel"); return 27; }
        if(col < 9) { *first = 4, *span = 5; strcpy(cap, "Space"); return ' '; }
        code = ":-."[col - 9];
    }
    cap[0] = (char)code;
    return code;
}

/* cell boundaries: the lines between the keys are at these, and a key's face is between them */
static int line_x(int col) { return ox + col * (ow - 1) / COLS; }
static int line_y(int row) { return oy + row * (oh - 1) / ROWS; }

static void draw_key(int row, int first) {
    char cap[8];
    int f, span, code = key_at(row, first, &f, &span, cap), k = row * COLS + f;
    int x = line_x(f) + 1, y = line_y(row) + 1, w = line_x(f + span) - x, h = line_y(row + 1) - y;
    int special = code < 32 || code == ' ', fg = special ? C_BRIGHT : C_TEXT, bg = special ? C_BAR : C_KEY;
    if((code == K_SHIFT && shift) || (code == K_SYM && sym)) fg = C_BACK, bg = C_ACCENT;
    if(k == pressed) fg = C_SELTEXT, bg = C_SELECT;
    scr_label(x, y, w, h, cap, fg, bg);
}

void osk_draw(void) {
    char cap[8];
    int f, span;
    scr_rect(ox, oy, ow, oh, C_LINE);           /* the outlines: what the faces leave */
    for(int row = 0; row < ROWS; row++)
        for(int col = 0; col < COLS; col += span) { key_at(row, col, &f, &span, cap); draw_key(row, col); }
}

void osk_open(int x, int y, int w, int h, int symbols) {
    ox = x, oy = y, ow = w, oh = h;
    sym = symbols ? 1 : 0;
    shift = 0;
    pressed = -1;
    osk_draw();
}

static int key_under(int px, int py, int *row, int *first) {
    char cap[8];
    int span;
    if(px < ox || px >= ox + ow || py < oy || py >= oy + oh) return 0;
    for(*row = ROWS - 1; *row > 0 && py < line_y(*row); (*row)--) ;
    for(*first = COLS - 1; *first > 0 && px < line_x(*first); (*first)--) ;
    key_at(*row, *first, first, &span, cap);
    return 1;
}

int osk_press(int px, int py) {
    int row, first;
    if(!key_under(px, py, &row, &first)) return 0;
    pressed = row * COLS + first;
    draw_key(row, first);
    return 1;
}

int osk_held(void) {
    char cap[8];
    int f, span;
    return pressed >= 0 && key_at(pressed / COLS, pressed % COLS, &f, &span, cap) == 8 ? 8 : 0;
}

int osk_release(int px, int py) {
    char cap[8];
    int row, first, span, was = pressed, code;
    if(was < 0) return 0;
    pressed = -1;
    if(!key_under(px, py, &row, &first) || row * COLS + first != was) {     /* it slid off: nothing */
        draw_key(was / COLS, was % COLS);
        return 0;
    }
    code = key_at(row, first, &first, &span, cap);
    if(code == K_SHIFT) { shift = !shift; osk_draw(); return 0; }
    if(code == K_SYM) { sym = !sym; shift = 0; osk_draw(); return 0; }
    if(shift && code >= 32) { shift = 0; osk_draw(); }                      /* (a latch for one character) */
    else draw_key(row, first);
    return code;
}
