/* The calculator's printf (fxlibc) has no '*' width or precision: it skips
   the star and takes the next argument as the count, so "%.*s" prints
   garbage on the calculator but looks right on a PC. The simulator builds
   every file with this header (sim.sh, -include): a format with a star stops
   the simulator with a message instead of looking right. */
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
