/* allegro.h: what is left of Allegro in the Atomulator sources that atom.app builds (apps/atom), on the app's side (atom_app.c): a file name's
   extension, and the first gamepad as AtoMMC's joystick. GPL-2.0, as Atomulator. */
#ifndef ATOM_STUB_ALLEGRO_H
#define ATOM_STUB_ALLEGRO_H

char *get_extension(const char *name);          /* the text after the last dot, or the name's end */

extern int joy_left, joy_right, joy_up, joy_down;
extern struct atom_joy { struct { int b; } button[1]; } joy[1];
#define poll_joystick() 0

#endif
