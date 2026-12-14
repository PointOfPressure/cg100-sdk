/* cg: the tickless key wait's policy (GINT1).

   Pure, so tests/gint1test.py runs it on the host. sys.c's cg_idle_for()
   uses it on the CG100+ gint (GINT_CU): it sleeps to the caller's deadline,
   and the key scanner's interrupt wakes it on a key. That interrupt is the
   OS's own set-up, but whether it wakes an add-in is only known on the
   calculator, so it is trusted only once it has been seen to:

     UNSEEN  armed, but the wait still ends every tick (16 ms): exactly the
             old behaviour. A wake by the interrupt that finds a key down ->
             WORKS. Three presses found by the tick instead -> OFF.
     WORKS   sleeps up to CG_IDLE_CAP_MS (or the deadline) while no key is
             down. A key found down by a timeout (the interrupt did not
             come) -> OFF; so do CG_KW_EMPTY_MAX wakes in a row with no key.
     OFF     never armed again this session: every tick, as before.

   While a key is down, the USB link is open (the rig, the laptop) or Fast's
   clock is up, the sleep is at most a tick (or Fast's drop time). */
#ifndef CG_IDLE_H
#define CG_IDLE_H

#include <stdbool.h>

#define CG_KW_UNSEEN 0
#define CG_KW_WORKS 1
#define CG_KW_OFF (-1)
#define CG_IDLE_CAP_MS 1000
#define CG_KW_EMPTY_MAX 8
#define CG_KW_MISS_MAX 3

/* the wait's reasons, as <gint/cu.h>'s CU_WAKE_* */
#define CG_WAKE_TIMEOUT 0x01
#define CG_WAKE_KEY     0x02
#define CG_WAKE_OTHER   0x04

typedef struct { int kw, empty, miss; } cg_kw_t;

/* How long to sleep (0: not at all) and whether to arm the key wake.
   ms: the caller's deadline (< 0: none); down: a key is held now; kw_ok:
   gint can arm the interrupt here; usb: the link is open; high: Fast's
   clock is up; tick: the clock's tick; drop: Fast's drop time */
static inline int cg_idle_plan(cg_kw_t const *s, int ms, bool down, bool kw_ok,
    bool usb, bool high, int tick, int drop, bool *arm)
{
    int cap = (down || s->kw != CG_KW_WORKS || usb) ? tick : CG_IDLE_CAP_MS;
    if(high && cap > drop) cap = drop;
    if(ms < 0 || ms > cap) ms = cap;
    if(ms < 0) ms = 0;
    *arm = ms > 0 && !down && kw_ok && s->kw != CG_KW_OFF;
    return ms;
}

/* What the wait showed. armed: cg_idle_plan said so; why: CG_WAKE_*;
   now_down: a key is held after it */
static inline void cg_idle_learn(cg_kw_t *s, bool armed, bool kw_ok, int why, bool now_down)
{
    if(!armed) {
        if(s->kw == CG_KW_UNSEEN && !kw_ok) s->kw = CG_KW_OFF;
        return;
    }
    if(why & CG_WAKE_KEY) {
        if(now_down) { s->kw = CG_KW_WORKS; s->empty = 0; s->miss = 0; }
        else if(++s->empty >= CG_KW_EMPTY_MAX) s->kw = CG_KW_OFF;
        return;
    }
    if(now_down && (why & CG_WAKE_TIMEOUT)) {
        if(s->kw == CG_KW_WORKS) s->kw = CG_KW_OFF;
        else if(++s->miss >= CG_KW_MISS_MAX) s->kw = CG_KW_OFF;
    }
}

#endif
