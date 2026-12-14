/* CLK1: the CPU clock. Normal (the default) never touches the clock; Fast
   raises the CPU while CG100+ works and puts the OS's own clock back while it
   waits for keys; Battery Saver runs the CPU at a quarter of the OS's clock
   base frequency. REPORT-clk1.md has the registers and where each value comes
   from (OS 02.20's own start-up code, gint's fx-CG100 presets).

   What changes, and what never does:
   - Fast: FRQCR = gint's fx-CG100 F4 (PLL x32: CPU 235.9 MHz, SuperHyway 118.0)
     with the bus and peripheral dividers set so that the bus clock (58.98 MHz:
     flash, SDRAM, LCD) and the peripheral clock (29.49 MHz: TMU timers, USB)
     are the OS's. Every bus wait state (CS0WCR ...) stays the OS's own.
   - Battery Saver: only the CPU divider, /4 instead of /2 (58.98 MHz, as the
     OS's own slow-clock code sets it, 0x80020910); nothing else moves.
   - Every other register (FLLFRQ, BSC) is written back with the OS's own value.
   - Nothing is raised or lowered unless the clock found at start is exactly
     the OS 02.20 / 02.00 start-up clock (FRQCR fields 0x0F001102, FLLFRQ 0x4384).
   - Before any OS call (file read or write, the OS's power-off, the battery
     reading) and when the add-in ends, the OS's exact clock is put back first.
   - While the USB link is open (cg_remote_open) every mode is at the OS's
     clock, and the link only opens at the OS's clock. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

enum { CG_CLOCK_SAVER = 0, CG_CLOCK_NORMAL = 1, CG_CLOCK_FAST = 2 };
/* the levels: below the OS's, the OS's own, raised */
enum { CG_CLOCK_LOW = -1, CG_CLOCK_OS = 0, CG_CLOCK_HIGH = 1 };

/* Fast drops back to the OS's clock this long after the add-in starts to wait
   for a key (so typing and a held arrow do not relock the PLL at every key) */
#define CG_CLOCK_DROP_MS 250

/* cg_init(): reads the clock the OS left (before anything is changed). Not
   called on a safe start (DEL held at launch): then nothing here ever writes */
void cg_clock_init(void);
/* The power mode; Saver goes to its level at once, Normal and Fast to the OS's */
void cg_clock_mode(int mode);
int cg_clock_get_mode(void);
/* A key was taken: work starts. Fast raises (never while the USB link is open) */
void cg_clock_work(void);
/* Waiting for a key (cg_idle): back to the mode's own level (Fast: after
   CG_CLOCK_DROP_MS of waiting) */
void cg_clock_wait(void);
/* The OS's exact clock now (before an OS call, at the end). Nothing is written
   when it is already there: in Normal mode the clock is never written at all. */
void cg_clock_os(void);
/* Now: CG_CLOCK_LOW, CG_CLOCK_OS or CG_CLOCK_HIGH */
int cg_clock_level(void);
/* The clock at start was the known OS one (Fast and Saver can act) */
bool cg_clock_known(void);
/* How many times the clock registers were written (tests, Diagnostics) */
int cg_clock_writes(void);

/* Pure (host tests): FRQCR for a level, given the OS's FRQCR and FLLFRQ; 0 when
   refused (an unknown OS clock, or a bad level). The reserved bits the OS
   keeps (0x000F00F0) are kept, as the OS's own code does. */
uint32_t cg_clock_frqcr(uint32_t os_frqcr, uint32_t os_fllfrq, int level);
/* Pure: a clock's frequency in Hz from FRQCR and FLLFRQ (with the PLL and FLL
   on, as the OS has them): which = 'I' CPU, 'S' SuperHyway, 'B' bus, 'P' peripheral */
uint32_t cg_clock_hz(uint32_t frqcr, uint32_t fllfrq, char which);
