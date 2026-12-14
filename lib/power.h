/* PWR1: switching the calculator off the OS's own way (lib/power.c). */
#ifndef CG_POWER_H
#define CG_POWER_H

#include <stdbool.h>
#include <stdint.h>

/* The address of the OS's PowerOff on this OS, or 0. Known: 02.20.0000 (gint's
   CASIOWIN API 3) 0x80306F50 and 02.00.0000 (API 2) 0x802A2428, each only when
   the function's bytes in rom (the OS as seen from 0x80000000) are exactly the
   stock ones. Pure (no OS call): cgos/tests/pwr1test.py runs it on the images. */
uint32_t cg_power_off_addr(char const *version, int api, uint8_t const *rom);

/* Turns the calculator off as SHIFT+AC does on the OS: the OS's own PowerOff
   (its off message for a second, panel and backlight off, the CPU asleep
   between the RTC's ticks) inside one world switch, as for a file call. It
   returns when ON is pressed, with the OS's backlight level back on; the
   add-in then redraws its screen. Save everything first: if the calculator is
   left off long enough the OS may restart on ON instead (CG100+: vars_resume).
   Returns false at once, having done nothing, on any OS not listed above or
   while the rig replays keys (cg_files_sandbox): the caller keeps its own off. */
bool cg_power_off(void);
/* BAT2: the same with PowerOff's r4: 1 as above, 0 without the off message
   (the OS's off when the batteries are dead, BAT2) */
bool cg_power_off_with(int message);

/* BOOT2: called the moment PowerOff returns (ON), before the link or anything
   else: on ON the OS's own wake (LCD init, 02.20 0x80073FB0 with 1) paints its
   384 x 216 area white and lights the backlight before the add-in has control;
   an add-in whose next picture is dark can put it up here at once. NULL: none. */
extern void (*cg_power_wake)(void);

#endif
