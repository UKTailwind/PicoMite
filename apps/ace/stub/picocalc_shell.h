/* picocalc_shell.h: the PicoCalc shell, which the menu's last item went back to (its Exit to shell). Here that item is
   Exit to MMBasic (patches/0001), and these let it go (ace_pico.c): the program ends, as Ctrl+Alt+End ends it. */
#ifndef ACE_PICOCALC_SHELL_H
#define ACE_PICOCALC_SHELL_H
#include <stdbool.h>

bool picocalc_shell_loader_present(void);
bool picocalc_shell_card_present(void);
void picocalc_shell_exit(void);

#endif
