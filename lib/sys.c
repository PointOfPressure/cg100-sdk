/* cg: start-up, clock, memory. */
#include "cg.h"
#include "exam.h"
#include "tlb/tlb.h"
#include "clock.h"

#include <gint/clock.h>
#include <gint/cpu.h>
#include <gint/drivers/r61524.h>
#include <gint/hardware.h>
#include <gint/kmalloc.h>
#include <gint/timer.h>
#include <stdlib.h>
#include <string.h>
#include <gint/usb.h>
#if defined(GINT_CU) && GINT_CU >= 1
#include <gint/cu.h>
#include "idle.h"
#endif

/* Provided by the CG100 gint fork: which OS address table gint picked. */
extern int gint_cg100_get_CASIOWIN_API(void);

#define TICK_MS 4
#define KEYSC ((volatile uint16_t *)0xa44b0000)

static char g_os[11];
static volatile uint32_t g_ms;
static int g_timer = -1;
static volatile int g_tick = TICK_MS;   /* BAT1: ms per tick now (cg_tick_ms) */
static volatile bool g_chord_on = true;
static volatile int g_chord_ms;
static volatile bool g_abort_armed;

/* Set to true before cg_init() to show each start-up step on screen. If the
   add-in dies while starting, the last line shown names the step. */
bool cg_trace = false;
/* The remote link is opened by cg_init() unless this is set to false first. */
bool cg_remote = true;

static void trace(int step, char const *what)
{
    if(!cg_trace)
        return;
    if(step == 1)
        dclear(C_WHITE);
    dprint(8, 8 + 14 * (step - 1), C_BLACK, "start %d: %s", step, what);
    dupdate();
}

char const *cg_os_version(void)
{
    if(!g_os[0]) {
        char const *v = (char const *)0x80020020;
        for(int i = 0; i < 10; i++)
            g_os[i] = (v[i] >= 0x20 && v[i] < 0x7f) ? v[i] : '?';
    }
    return g_os;
}

static bool supported(void)
{
    if(gint[HWCALC] != HWCALC_FXCG100)
        return false;
    char const *v = cg_os_version();
    int api = gint_cg100_get_CASIOWIN_API();
    return (!memcmp(v, "02.20.0000", 10) && api == 3)
        || (!memcmp(v, "02.00.0000", 10) && api == 2);
}

/* Linker symbols (gint's fxcg50.ld): the sections copied out of the image.
   The furthest end is the end of the binary. */
extern char srom[], ldata[], sdata[], lilram[], silram[], lxyram[], sxyram[];

uint32_t cg_image_size(void)
{
    uintptr_t end = 0x00300000u + (uintptr_t)srom, e;
    e = (uintptr_t)ldata + (uintptr_t)sdata;
    if(e > end) end = e;
    e = (uintptr_t)lilram + (uintptr_t)silram;
    if(e > end) end = e;
    e = (uintptr_t)lxyram + (uintptr_t)sxyram;
    if(e > end) end = e;
    return end - 0x00300000u;
}

/* 250 Hz unless cg_tick_ms() changed it. Also watches the kill chord, so it works inside an endless loop:
   SHIFT (0x71) + 7 (0x41) + 3 (0x23) + AC (0x07), read from the raw matrix. */
static void chord_step(int ms)
{
    bool chord = g_chord_on
        && (KEYSC[3] & 0x4000)    /* row 7, column 6: SHIFT */
        && (KEYSC[2] & 0x0040)    /* row 4, column 6: 7 */
        && (KEYSC[1] & 0x0010)    /* row 2, column 4: 3 */
        && (KEYSC[0] & 0x0001);   /* row 0, column 0: AC */
    g_chord_ms = chord ? g_chord_ms + ms : 0;
    if(g_chord_ms >= 2000 && g_abort_armed) {
        g_abort_armed = false;
        abort();   /* gint runs the destructors, then returns to MPM */
    }
}

static int tick(void)
{
    g_ms += g_tick;
    chord_step(g_tick);
    return TIMER_CONTINUE;
}

/* GINT1: on the CG100+ gint, real time from its free-running clock */
#if defined(GINT_CU) && GINT_CU >= 1
static bool g_cu;               /* cu_clock running: cg_ms() is real time */
static uint32_t g_cu0;          /* cu_clock_ms() at cg_init */
static cg_kw_t g_kw;            /* the key wake's state (idle.h) */
#endif

void cg_kill_chord(bool enabled)
{
    g_chord_on = enabled;
}

uint32_t cg_ms(void)
{
#if defined(GINT_CU) && GINT_CU >= 1
    if(g_cu)
        return cu_clock_ms() - g_cu0;
#endif
    return g_ms;
}

void cg_sleep_ms(int ms)
{
    if(ms > 0)
        sleep_us((uint64_t)ms * 1000);
}

/* BAT1: the clock's timer at ms per tick */
static void clock_start(int ms)
{
    g_tick = ms;
    g_timer = timer_configure(TIMER_ANY, (uint64_t)ms * 1000, GINT_CALL(tick));
    if(g_timer >= 0)
        timer_start(g_timer);
}

void cg_tick_ms(int ms)
{
    if(ms <= 0)
        ms = TICK_MS;
    if(g_timer < 0 || ms == g_tick)
        return;
    timer_stop(g_timer);
    g_timer = -1;
    clock_start(ms);
}

void cg_remote_idle(void);

/* BAT1: asleep until the next tick. sleep() also ends on any other
   interrupt (USB, DMA), so it goes back to sleep until the clock has moved. */
static void idle_tick(void)
{
    cg_clock_wait();        /* CLK1: waiting: back to the power mode's own clock */
    cg_remote_idle();
    uint32_t t = g_ms;
    if(g_timer < 0) {
        sleep_us((uint64_t)g_tick * 1000);
        return;
    }
    while(g_ms == t)
        sleep();
}

#if defined(GINT_CU) && GINT_CU >= 1
extern uint8_t cg_remote_rows[12];
static bool any_down(void)
{
    for(int i = 0; i < 6; i++)
        if(KEYSC[i]) return true;
    for(int i = 0; i < 12; i++)
        if(cg_remote_rows[i]) return true;
    return false;
}
#endif

/* GINT1: see cg.h. The tick (the kill chord's watch while working) is paused
   during the sleep; with a key down the chord is counted here instead. */
#if defined(GINT_CU) && GINT_CU >= 1
_Static_assert(CG_WAKE_TIMEOUT == CU_WAKE_TIMEOUT && CG_WAKE_KEY == CU_WAKE_KEY
    && CG_WAKE_OTHER == CU_WAKE_OTHER, "lib/idle.h's wake reasons are gint's");
#endif

void cg_idle_for(int ms)
{
#if defined(GINT_CU) && GINT_CU >= 1
    if(!g_cu || g_timer < 0) {
        idle_tick();
        return;
    }
    cg_clock_wait();
    cg_remote_idle();
    bool down = any_down(), kw_ok = cu_keywake_available(), armed;
    ms = cg_idle_plan(&g_kw, ms, down, kw_ok, usb_is_open(),
        cg_clock_level() == CG_CLOCK_HIGH, g_tick, CG_CLOCK_DROP_MS, &armed);
    if(ms <= 0)
        return;
    uint32_t t0 = cg_ms();
    timer_pause(g_timer);
    int why = cu_wait_ms(ms, CU_WAIT_ANY | (armed ? CU_WAIT_KEY : 0));
    timer_start(g_timer);
    bool now_down = any_down();
    if(down || now_down)
        chord_step((int)(cg_ms() - t0));
    cg_idle_learn(&g_kw, armed, kw_ok, why, now_down);
#else
    (void)ms;
    idle_tick();
#endif
}

void cg_idle(void)
{
    cg_clock_wait();        /* CLK1: waiting: back to the power mode's own clock
                               (again in the paths below; a second call is a no-op) */
#if defined(GINT_CU) && GINT_CU >= 1
    if(g_cu) {
        cg_idle_for(g_tick);
        return;
    }
#endif
    idle_tick();
}

void cg_update_rect(int x0, int y0, int x1, int y1)
{
    if(x0 < 0) x0 = 0;
    if(y0 < 0) y0 = 0;
    if(x1 > DWIDTH - 1) x1 = DWIDTH - 1;
    if(y1 > DHEIGHT - 1) y1 = DHEIGHT - 1;
    if(x1 < x0 || y1 < y0)
        return;
    r61524_display_rect(gint_vram, x0, x1, y0, y1);
}

size_t cg_ram_free(void)
{
    static char const *const arenas[] = { "_uram", "_ld1" };
    size_t total = 0;
    for(int i = 0; i < 2; i++) {
        kmalloc_arena_t *a = kmalloc_get_arena(arenas[i]);
        if(!a)
            continue;
        kmalloc_gint_stats_t *s = kmalloc_get_gint_stats(a);
        if(s)
            total += s->free_memory;
    }
    return total;
}

/* BOOT1: the loader's info list (r5 at the start; gint keeps it as
   gint_load_info): u32 pairs, tag then value, tag 0 last. Tag 0x20 with value 1:
   the loader started this add-in at power-on (cu-loader, "Start in CG100+").
   Anything odd (no list, not in RAM, no end in 16 pairs): no. */
extern uint32_t *gint_load_info;
bool cg_power_on_start(void)
{
    uintptr_t a = (uintptr_t)gint_load_info;
    if(!a || (a & 3) || a < 0x8C000000u || a > 0x8CFFFF80u)
        return false;
    uint32_t const *p = gint_load_info;
    for(int i = 0; i < 16; i++, p += 2) {
        if(p[0] == 0)
            return false;
        if(p[0] == 0x20)
            return p[1] == 1;
    }
    return false;
}

/* fxlibc leaves %f/%e/%g out of printf unless asked (it saves space) */
extern void __printf_enable_fp(void);

/* EZ3 (Critor, 8 Dec): refused in Exam Mode, the add-in used to vanish with no
   reason. Now one line says why ("CG100+ doesn't run in Exam Mode", the name
   from the add-in's cg_app_name if it has one), until any key, then cg_init
   still returns false. The decision is made before this and nothing here can
   change it. Only gint's display (VRAM, dupdate's DMA to the panel) and two
   read-only registers: the key matrix and the RTC's 64 Hz counter (a 30 s
   limit, so a calculator left alone still powers off). No OS call, heap, UTLB,
   timer, file or USB. tests/examcalc.py checks, in each calculator ELF, that the
   refusing path calls this alone and that this calls only cg_exam_text (exam.c,
   which calls nothing), dclear, dtext_opt and r61524_display (dupdate's driver). */
extern char const cg_app_name[] __attribute__((weak));
#define R64CNT (*(volatile uint8_t const *)0xa413fec0)
static inline __attribute__((always_inline)) bool exam_any_key(void)
{
    for(int i = 0; i < 6; i++)
        if(KEYSC[i])
            return true;
    return false;
}
/* wait until any key is down (down) or every key is up (!down); false at the time limit */
static inline __attribute__((always_inline)) bool exam_wait(bool down, int *ticks)
{
    uint8_t last = R64CNT;
    for(uint32_t spin = 0; spin < 400000000u; spin++) {
        if(exam_any_key() == down)
            return true;
        uint8_t now = R64CNT;
        if(now != last && ++*ticks > 64 * 30)
            return false;
        last = now;
    }
    return false;
}
__attribute__((noinline)) void cg_exam_say(void)
{
    char line[48];
    cg_exam_text((char const *)0x80020020, cg_app_name, line, sizeof line);
    dclear(C_WHITE);
    dtext_opt(DWIDTH / 2, DHEIGHT / 2 - 10, C_BLACK, C_NONE, DTEXT_CENTER, DTEXT_MIDDLE, line, -1);
    dtext_opt(DWIDTH / 2, DHEIGHT / 2 + 10, C_BLACK, C_NONE, DTEXT_CENTER, DTEXT_MIDDLE, CG_EXAM_PRESS, -1);
    /* the panel driver itself, as dupdate does (DMA, waited for): not dupdate, which an add-in
       may wrap (CG100+'s theme.c), so none of the add-in's own code runs here */
    r61524_display(gint_vram, 0, 224, R61524_DMA_WAIT);
    /* the key that started the add-in comes up first (else it would start it again), then any
       key, then that key comes up too: nothing is left for the menu the OS goes back to */
    int ticks = 0;
    if(exam_wait(false, &ticks) && exam_wait(true, &ticks))
        exam_wait(false, &ticks);
}

bool cg_init(void)
{
    /* EXAMLOCK: in CASIO's Exam Mode, or on an OS whose Exam Mode log is not
       proved, return to the OS: no OS call, no heap or UTLB change (exam.h).
       Flash reads only, then (EZ3) the one-line reason on the display until a
       key (cg_exam_say above), and nothing else. */
    if(!cg_exam_allowed((char const *)0x80020020, (uint8_t const *)CG_EXAM_LOG)) {
        cg_exam_say();                  /* EZ3: one line saying why, until a key */
        return false;
    }
    __printf_enable_fp();
    /* No OS call, heap or UTLB change before this check. */
    if(!supported()) {
        dclear(C_WHITE);
        dtext(8, 8, C_BLACK, "This add-in needs an fx-CG100 on OS 02.20 or 02.00.");
        dprint(8, 24, C_BLACK, "This OS: %s", cg_os_version());
        dupdate();
        sleep_ms(4000);
        return false;
    }

    /* The OS heap is replaced by a refusing arena (noosheap.c); drop it from
       the list too, so malloc() only ever uses our own RAM. */
    trace(1, "calculator and OS accepted");
    kmalloc_arena_t *os = kmalloc_get_arena("_os");
    if(os)
        kmalloc_remove_arena(os);

    /* DEL held: safe start, before the UTLB is touched. */
    bool safe = (KEYSC[2] & 0x0008) != 0;   /* row 4, column 3 */
    /* CLK1: the clock the OS left, read before anything is changed (clock.h).
       Not on a safe start: then the clock is never touched (a way back to the
       OS's clock if a power mode ever gave trouble: set Normal, start again) */
    if(!safe)
        cg_clock_init();
    trace(2, safe ? "protecting code pages (safe start)" : "protecting code pages");
    gtlb_init(safe, cg_image_size());
    trace(3, "starting the clock");

    g_ms = 0;
    g_abort_armed = true;
    clock_start(TICK_MS);
    if(g_timer < 0)
        g_abort_armed = false;
#if defined(GINT_CU) && GINT_CU >= 1
    /* GINT1: the free-running clock (cg_ms) and the tickless key waits */
    g_cu = cu_clock_start();
    g_cu0 = g_cu ? cu_clock_ms() : 0;
    g_kw = (cg_kw_t){ CG_KW_UNSEEN, 0, 0 };
#endif

    /* BAT1: gint's own keyboard driver scans the keys 128 times a second
       for getkey(), which add-ins on this base never use (keys.c reads the
       chip itself, the kill chord is watched above). Its timer woke the CPU
       128 times a second for nothing: stop it. */
    {
        extern int16_t keysc_tid;
        if(keysc_tid >= 0) {
            timer_stop(keysc_tid);
            keysc_tid = -1;
        }
    }

    /* The remote link (screenshots and key presses from the laptop). Skipped
       on a safe start. */
    if(cg_remote && !safe) {
        trace(4, "opening the USB link");
        cg_remote_start();
    }
    trace(5, "waiting for keys to be released");
    key_wait_release();
    keys_update();
    trace(6, "started");
    return true;
}

void cg_quit(void)
{
    cg_clock_os();          /* CLK1: the OS's exact clock before anything else */
    key_wait_release();
    cg_remote_stop();
    g_abort_armed = false;
    if(g_timer >= 0) {
        timer_stop(g_timer);
        g_timer = -1;
    }
}

/* Put MPM's page layout back on every way out, abort() included: gint runs
   destructors after exit() and after abort(). */
__attribute__((destructor))
static void cg_unprotect(void)
{
    g_abort_armed = false;
    cg_clock_os();          /* CLK1: (gint's CPG driver also restores it as it leaves) */
    gtlb_quit();
}
