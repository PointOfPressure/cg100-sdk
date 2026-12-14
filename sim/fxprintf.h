/* The calculator's printf is fxlibc's, not a PC's. Most formats print the same,
   but a few don't: '*' width or precision (skipped: "%.*s" prints garbage), %a
   (prints nothing), %.0s (prints the whole string), %#g (drops trailing zeros),
   %lc/%ls. The simulator builds every file with this header (sim.sh, -include):
   such a format stops the simulator with a message (sim.c, fmt_check) instead
   of looking right on the PC. */
#ifndef CG_SIM_FXPRINTF_H
#define CG_SIM_FXPRINTF_H
#include <stdio.h>
#include <stdarg.h>
#include <stddef.h>
int sim_snprintf(char *out, size_t size, char const *fmt, ...) __attribute__((format(printf, 3, 4)));
int sim_sprintf(char *out, char const *fmt, ...) __attribute__((format(printf, 2, 3)));
int sim_vsnprintf(char *out, size_t size, char const *fmt, va_list args) __attribute__((format(printf, 3, 0)));
int sim_vsprintf(char *out, char const *fmt, va_list args) __attribute__((format(printf, 2, 0)));
#ifndef SIM_NO_FXPRINTF
#define snprintf sim_snprintf
#define sprintf sim_sprintf
#define vsnprintf sim_vsnprintf
#define vsprintf sim_vsprintf
#endif
#endif
