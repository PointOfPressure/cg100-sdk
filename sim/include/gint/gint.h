/* Host stand-in for gint/gint.h: the calls that freeze or reset a CG100. */
#ifndef GINT_GINT
#define GINT_GINT
#include <stdbool.h>
#define CG_FORBID(why) __attribute__((error(why)))
void gint_osmenu(void) CG_FORBID("gint_osmenu() is not allowed on the CG100: quit by calling cg_quit() and returning from main().");
void gint_poweroff(bool show_logo) CG_FORBID("gint_poweroff() is not allowed on the CG100: use cg_power_off() from power.h.");
void gint_set_quit_handler(void *f, bool run) CG_FORBID("gint_set_quit_handler() is not allowed on the CG100: quit by returning from main().");
#endif
