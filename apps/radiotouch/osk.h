/* osk.h: radiotouch.app's on-screen keyboard (osk.c). MIT License, as pmimg.h. */
#ifndef RADIOTOUCH_OSK_H
#define RADIOTOUCH_OSK_H

#define OSK_CLEAR 0x15                          /* Clr's code (Ctrl-U): what is typed, gone */

void osk_open(int x, int y, int w, int h, int symbols);    /* placed, on its letters or its figures, and drawn */
void osk_draw(void);
int  osk_press(int px, int py);                 /* a touch has landed: its key shown pressed. 1 if it is on a key */
/* the touch has gone, from px, py: the pressed key's code if it is still on it (a character, 8 Bsp, 13 Ent, 27
   Cancel, OSK_CLEAR), or 0 (Sh and the figures' key, which change the keyboard; a touch that slid off its key) */
int  osk_release(int px, int py);
int  osk_held(void);                            /* the pressed key's code if it repeats while held (Bsp), or 0 */
#endif
