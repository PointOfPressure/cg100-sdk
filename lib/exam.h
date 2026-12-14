/* cg: is the calculator in CASIO's Exam Mode? (EXAMLOCK)
   No add-in may run in Exam Mode: cg_init() calls cg_exam_allowed() before
   anything else and returns false (nothing drawn, no OS call) unless it says yes.
   Plain C, no gint: the simulator builds it too. */
#ifndef CG_EXAM_H
#define CG_EXAM_H

#include <stdbool.h>
#include <stdint.h>

/* The OS's own Exam Mode record log in flash (P2: uncached, never translated, so
   readable with the add-in's TLB in place). 0x800 slots of 64 bytes; the same in
   OS 02.00 and 02.20. Full description: ~/dev/cu-loader/NOTES.md, "Exam Mode". */
#define CG_EXAM_LOG    0xA0B20000u
#define CG_EXAM_SLOTS  0x800
#define CG_EXAM_SLOT   64

enum { CG_EXAM_OFF, CG_EXAM_ON, CG_EXAM_UNKNOWN };

/* What the log says: CG_EXAM_ON exactly when the OS's IsExamMode would say so;
   CG_EXAM_UNKNOWN for a log the OS never leaves (no free slot, a state value it
   never writes). */
int cg_exam_state(uint8_t const *log);

/* True only on an OS whose log was proved (02.00.0000, 02.20.0000) and whose log
   says CG_EXAM_OFF. Fail closed: everything else is false. version: the 10
   characters at 0x80020020. */
bool cg_exam_allowed(char const *version, uint8_t const *log);

/* EZ3: what a refused add-in says before it returns (lib/sys.c cg_exam_say; the
   simulator prints the same): "<name> doesn't run in Exam Mode" (the add-in's
   cg_app_name, else "This add-in"), or on an OS without the proved check
   "<name> needs OS 02.20 or 02.00"; then this line, until any key. */
#define CG_EXAM_PRESS "Press any key"
void cg_exam_say(void);
/* The first line into out (size bytes): version as for cg_exam_allowed, name NULL for
   "This add-in". Plain loops, no call (tests/examcalc.py checks it). */
void cg_exam_text(char const *version, char const *name, char *out, int size);

#endif
