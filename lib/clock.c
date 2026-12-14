/* CLK1: the CPU clock (clock.h). The registers (SH7305 CPG, as gint names them):
     FRQCR  0xA4150000  KICK 31 | STC 29-24 (PLL x(STC+1)) | IFC 23-20 (CPU)
                        | SFC 15-12 (SuperHyway) | BFC 11-8 (bus) | P1FC 3-0 (peripheral);
                        each divider is 2^(n+1)
     FLLFRQ 0xA4150050  SELXM 14 | FLF 10-0: the FLL multiplies 32768 Hz by FLF (halved with SELXM)
   OS 02.20's start-up (0x800202C0, the same in its boot code at 0x80000xxx) writes
   FLLFRQ = 0x4384 (x450: 14.7456 MHz) and FRQCR = (FRQCR & 0x000F00F0) | 0x8F001102
   (PLL x16: 235.93 MHz; CPU /2 117.96, SuperHyway /4 58.98, bus /4 58.98,
   peripheral /8 29.49 MHz), and nothing else in the OS writes FRQCR.

   The writes go through gint's cpg_set_overclock_setting() (what CGDoom and
   OutRun use at F4 on the fx-CG100): it waits for DMA and the display, masks
   interrupts, sets 18 flash wait cycles during the change, writes FLLFRQ and
   FRQCR, kicks, waits for the PLL to lock (LSTATS), then writes the bus
   settings (here: the OS's own, unchanged) and rescales the TMU timers if the
   peripheral clock moved (it never does here).

   CG_CLOCK_HOST: the simulator and the host test, with a register file of their
   own (cg_clock_host_regs) and no gint. */
#include "clock.h"

#define F_MASK  0x3FF0FF0Fu   /* STC, IFC, SFC, BFC, P1FC */
#define F_OS    0x0F001102u   /* x16, /2, /4, /4, /8: the OS's start-up clock */
#define F_HIGH  0x1F001203u   /* x32, /2, /4, /8, /16: gint's fx-CG100 F4 */
#define F_LOW   0x0F101102u   /* x16, /4, /4, /4, /8: the OS's CPU divider of its slow clock */
#define FLL_OS  0x00004384u

uint32_t cg_clock_frqcr(uint32_t os_frqcr, uint32_t os_fllfrq, int level)
{
    if((os_frqcr & F_MASK) != F_OS || os_fllfrq != FLL_OS)
        return 0;
    uint32_t keep = os_frqcr & 0x000F00F0u;
    if(level == CG_CLOCK_OS) return os_frqcr;
    if(level == CG_CLOCK_HIGH) return keep | F_HIGH;
    if(level == CG_CLOCK_LOW) return keep | F_LOW;
    return 0;
}

uint32_t cg_clock_hz(uint32_t frqcr, uint32_t fllfrq, char which)
{
    uint32_t fll = fllfrq & 0x7FF;
    if(fllfrq & 0x4000) fll >>= 1;
    uint64_t base = 32768ull * fll * (((frqcr >> 24) & 0x3F) + 1);
    int f = which == 'I' ? (int)((frqcr >> 20) & 15) : which == 'S' ? (int)((frqcr >> 12) & 15)
          : which == 'B' ? (int)((frqcr >> 8) & 15) : which == 'P' ? (int)(frqcr & 15) : -1;
    if(f < 0) return 0;
    return (uint32_t)(base >> (f + 1));
}

#ifdef CG_CLOCK_HOST
/* FRQCR, FLLFRQ as the OS leaves them (the sim and tests may change them first) */
uint32_t cg_clock_host_regs[2] = { 0x0F011112u, FLL_OS };
uint32_t cg_ms(void);
bool cg_remote_open(void);
/* the simulator's log (sim.c, SIM_CLOCKLOG) */
void cg_clock_trace(char const *what, uint32_t frqcr) __attribute__((weak));
#else
#include "cg.h"
#include <gint/clock.h>
#include <gint/mpu/cpg.h>
static struct cpg_overclock_setting g_os_set;
#endif

static uint32_t g_os_frqcr, g_os_fll;
static bool g_known, g_init;
static int g_mode = CG_CLOCK_NORMAL, g_level = CG_CLOCK_OS, g_writes;
static bool g_waiting;
static uint32_t g_wait_from;

void cg_clock_init(void)
{
#ifdef CG_CLOCK_HOST
    g_os_frqcr = cg_clock_host_regs[0];
    g_os_fll = cg_clock_host_regs[1];
    g_known = cg_clock_frqcr(g_os_frqcr, g_os_fll, CG_CLOCK_HIGH) != 0;
#else
    cpg_get_overclock_setting(&g_os_set);
    g_os_frqcr = g_os_set.FRQCR;
    g_os_fll = g_os_set.FLLFRQ;
    /* and gint's reading of it agrees: CPU 117.96, bus 58.98, peripheral 29.49 MHz */
    clock_frequency_t const *f = clock_freq();
    g_known = cg_clock_frqcr(g_os_frqcr, g_os_fll, CG_CLOCK_HIGH) != 0
        && f->Iphi_f == 117964800 && f->Bphi_f == 58982400 && f->Pphi_f == 29491200;
#endif
    g_mode = CG_CLOCK_NORMAL;
    g_level = CG_CLOCK_OS;
    g_waiting = false;
    g_init = true;
}

static void set_level(int level)
{
    if(!g_init || level == g_level) return;
    uint32_t v = cg_clock_frqcr(g_os_frqcr, g_os_fll, level);
    if(level != CG_CLOCK_OS && (!g_known || !v)) return;
    g_writes++;
#ifdef CG_CLOCK_HOST
    cg_clock_host_regs[0] = v;
    cg_clock_host_regs[1] = g_os_fll;
    if(cg_clock_trace) cg_clock_trace(level == CG_CLOCK_HIGH ? "high" : level == CG_CLOCK_LOW ? "low" : "os", v);
#else
    if(level == CG_CLOCK_OS)
        cpg_set_overclock_setting(&g_os_set);       /* every value exactly as the OS left it */
    else {
        struct cpg_overclock_setting s = g_os_set;  /* the OS's FLLFRQ and bus settings */
        s.FRQCR = v;
        cpg_set_overclock_setting(&s);
    }
#endif
    g_level = level;
}

/* the USB link: every mode stays at the OS's clock while the module is powered
   (USB is untried at other clocks, and a clock change syncs gint's drivers,
   USB's too), so the clock is never written while the link is open */
static int base_level(void)
{
    return g_mode == CG_CLOCK_SAVER && !cg_remote_open() ? CG_CLOCK_LOW : CG_CLOCK_OS;
}

void cg_clock_mode(int mode)
{
    if(mode != CG_CLOCK_SAVER && mode != CG_CLOCK_FAST) mode = CG_CLOCK_NORMAL;
    g_mode = mode;
    g_waiting = false;
    set_level(base_level());
}

int cg_clock_get_mode(void) { return g_mode; }

void cg_clock_work(void)
{
    g_waiting = false;
    if(g_mode != CG_CLOCK_FAST) { set_level(base_level()); return; }    /* (Normal: already there, no write) */
    if(cg_remote_open()) { set_level(CG_CLOCK_OS); return; }     /* (base_level) */
    set_level(CG_CLOCK_HIGH);
}

void cg_clock_wait(void)
{
    if(g_level == base_level()) return;
    if(g_level != CG_CLOCK_HIGH) { set_level(base_level()); return; }
    uint32_t now = cg_ms();
    if(!g_waiting) { g_waiting = true; g_wait_from = now; }
    if((int32_t)(now - g_wait_from) >= CG_CLOCK_DROP_MS || cg_remote_open())
        set_level(base_level());
}

void cg_clock_os(void)
{
    set_level(CG_CLOCK_OS);
}

int cg_clock_level(void) { return g_level; }
bool cg_clock_known(void) { return g_known; }
int cg_clock_writes(void) { return g_writes; }
