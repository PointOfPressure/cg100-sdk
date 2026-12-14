/* CG100 SDK simulator: runs an add-in's own C on a PC, headless.

   The add-in is compiled natively with its main() renamed (sim.sh), together
   with lib/text.c and lib/keys.c (the real ones) and this file, which stands
   in for gint's drawing, lib/sys.c, lib/files.c and the keyboard chip.

   Time is virtual: it moves when the add-in sleeps, waits for keys, reads
   the clock, sends a frame or touches a file, so runs are repeatable. A key
   script ("RIGHT RIGHT EXE") is played against that clock; after each step
   the screen the calculator would show is written as a PNG, and log.txt
   lists the text and images on it.

   What it can't tell you: speed on the calculator, OS behaviour (files are a
   folder on the PC), and anything about the hardware. It is not a calculator
   test. */
#define SIM_NO_FXPRINTF
#include "fxprintf.h"
#include <gint/display.h>
#include "cg.h"
#include "battery.h"
#include "power.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <malloc.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>
#ifdef SIM_ZLIB
#include <zlib.h>
#endif
#ifdef SIM_SDL
#include <SDL2/SDL.h>
#endif

int cg_addin_main(void);

//--- Run state ----------------------------------------------------------------

static uint16_t vram[DWIDTH * DHEIGHT];
static uint16_t panel[DWIDTH * DHEIGHT];   /* what the screen shows */
uint16_t *gint_vram = vram;
struct dwindow dwindow = { 0, 0, DWIDTH, DHEIGHT };

static uint64_t now_us;                     /* virtual time */
static long frames;
static char const *out_dir = "sim-out";
static char files_dir[1024];
static FILE *log_file;
static bool frames_all = true;
static bool did_init, did_quit;
static int warnings;
static bool window_mode;
static int file_ops_now;            /* file calls since the last frame */
static int file_frames;             /* frames in a row that each had file calls */

#define DUPDATE_US   6000   /* a frame to the panel takes a few ms on the calculator */
#define FILE_OP_US   30000  /* a file call hands over to the OS: tens of ms */
#define CLOCK_READ_US 5     /* so a loop that only polls still moves on */
#define HEAP_BYTES   (6 << 20)

static void finish(char const *how, int code) __attribute__((noreturn));

static void logp(char const *fmt, ...) __attribute__((format(printf, 1, 2)));
static void logp(char const *fmt, ...)
{
    va_list a;
    va_start(a, fmt);
    if(log_file) {
        fprintf(log_file, "%7.3f  ", now_us / 1e6);
        vfprintf(log_file, fmt, a);
        fputc('\n', log_file);
    }
    va_end(a);
}

/* A problem the calculator would have: in the log and on stdout */
static void warn(char const *fmt, ...) __attribute__((format(printf, 1, 2)));
static void warn(char const *fmt, ...)
{
    char line[512];
    va_list a;
    va_start(a, fmt);
    vsnprintf(line, sizeof line, fmt, a);
    va_end(a);
    warnings++;
    logp("WARNING %s", line);
    printf("WARNING: %s\n", line);
}

/* Warn once per call site / message */
static char warned[64][96];
static int warned_n;
static bool once(char const *key)
{
    for(int i = 0; i < warned_n; i++)
        if(!strncmp(warned[i], key, 95))
            return false;
    if(warned_n < 64)
        snprintf(warned[warned_n++], 96, "%s", key);
    return true;
}

//--- printf as the calculator's fxlibc has it (fxprintf.h) ---------------------
// Checked in the fx-CG100 emulator with the toolchain's own fxlibc: h hh l ll z j t L
// work, precision works (%.3g, %.3s), but these don't do what a PC's printf does.

static void fmt_bad(char const *fmt, char const *what, char const *fix)
{
    char msg[400];
    snprintf(msg, sizeof msg, "printf format \"%s\" %s. Fix: %s", fmt, what, fix);
    warn("%s", msg);
    finish("stopped: unsupported printf format", 4);
}

static void fmt_check(char const *fmt)
{
    for(char const *p = fmt; p && *p; p++) {
        if(*p != '%')
            continue;
        p++;
        if(*p == '%')
            continue;
        bool alt = false, wide = false;
        int prec = -1;
        for(; *p && strchr("-+ #0'", *p); p++)
            if(*p == '#') alt = true;
        if(*p == '*')
            fmt_bad(fmt, "uses '*': the calculator's printf skips it and prints garbage",
                "cut the string first (memcpy into a buffer, then %s), or use a fixed width");
        while(*p >= '0' && *p <= '9') p++;
        if(*p == '.') {
            p++;
            if(*p == '*')
                fmt_bad(fmt, "uses '*': the calculator's printf skips it and prints garbage",
                    "cut the string first (memcpy into a buffer, then %s), or use a fixed width");
            prec = 0;
            while(*p >= '0' && *p <= '9') prec = prec * 10 + (*p++ - '0');
        }
        while(*p && strchr("hlzjtL", *p)) {
            if(*p == 'l' || *p == 'L') wide = true;
            p++;
        }
        if(!*p)
            break;
        if(*p == 'a' || *p == 'A')
            fmt_bad(fmt, "uses %a: the calculator's printf prints nothing for it", "use %g or %e");
        else if(!strchr("diouxXeEfFgGcspnm", *p))
            fmt_bad(fmt, "has a conversion the calculator's printf doesn't know",
                "use only %d %i %u %x %X %o %c %s %f %e %g %p (with h hh l ll z j t)");
        else if(*p == 's' && prec == 0)
            fmt_bad(fmt, "uses %.0s: the calculator's printf prints the whole string for it",
                "leave the %s out when there is nothing to print");
        else if(alt && (*p == 'g' || *p == 'G'))
            fmt_bad(fmt, "uses %#g: the calculator's printf drops the trailing zeros anyway",
                "use %.Nf for a fixed number of decimals");
        else if(wide && (*p == 'c' || *p == 's'))
            fmt_bad(fmt, "uses %lc or %ls: wide characters differ on the calculator",
                "write UTF-8 in a char string and print it with %s");
    }
}

int sim_vsnprintf(char *out, size_t size, char const *fmt, va_list args)
{
    fmt_check(fmt);
    return vsnprintf(out, size, fmt, args);
}
int sim_vsprintf(char *out, char const *fmt, va_list args)
{
    fmt_check(fmt);
    return vsprintf(out, fmt, args);
}
int sim_snprintf(char *out, size_t size, char const *fmt, ...)
{
    va_list a;
    va_start(a, fmt);
    int n = sim_vsnprintf(out, size, fmt, a);
    va_end(a);
    return n;
}
int sim_sprintf(char *out, char const *fmt, ...)
{
    va_list a;
    va_start(a, fmt);
    int n = sim_vsprintf(out, fmt, a);
    va_end(a);
    return n;
}

//--- What is on the screen, as text (log.txt) ---------------------------------

typedef struct {
    int x, y, w, h;
    int color;
    char what[16];          /* font or image name */
    char text[120];
    bool image;
} item_t;
#define MAX_ITEMS 400
static item_t items[MAX_ITEMS], shown[MAX_ITEMS];
static int n_items, n_shown;

static void item_add(item_t const *it)
{
    if(n_items == MAX_ITEMS) {
        memmove(items, items + 1, (MAX_ITEMS - 1) * sizeof *items);
        n_items--;
    }
    items[n_items++] = *it;
}

/* A filled rectangle over an item's whole box hides it */
static void items_cover(int x1, int y1, int x2, int y2)
{
    int j = 0;
    for(int i = 0; i < n_items; i++) {
        item_t *t = &items[i];
        bool covered = x1 <= t->x && y1 <= t->y && x2 >= t->x + t->w - 1 && y2 >= t->y + t->h - 1;
        if(!covered)
            items[j++] = *t;
    }
    n_items = j;
}

//--- Clock and key script -----------------------------------------------------

/* Key names for scripts: the K_ names without K_, and a few others */
static struct { char const *name; int code; } const keynames[] = {
    { "ON", K_ON }, { "HOME", K_HOME }, { "PREVTAB", K_PREVTAB }, { "UP", K_UP },
    { "NEXTTAB", K_NEXTTAB }, { "PGUP", K_PGUP }, { "SETTINGS", K_SETTINGS }, { "BACK", K_BACK },
    { "LEFT", K_LEFT }, { "OK", K_OK }, { "RIGHT", K_RIGHT }, { "PGDOWN", K_PGDOWN },
    { "SHIFT", K_SHIFT }, { "ALPHA", K_ALPHA }, { "VARIABLE", K_VARIABLE }, { "DOWN", K_DOWN },
    { "CATALOG", K_CATALOG }, { "TOOLS", K_TOOLS }, { "XTT", K_XTT }, { "FRAC", K_FRAC },
    { "SQRT", K_SQRT }, { "POW", K_POW }, { "SQUARE", K_SQUARE }, { "EXP", K_EXP },
    { "COMMA", K_COMMA }, { "SIN", K_SIN }, { "COS", K_COS }, { "TAN", K_TAN },
    { "LPAR", K_LPAR }, { "RPAR", K_RPAR }, { "7", K_7 }, { "8", K_8 }, { "9", K_9 },
    { "DEL", K_DEL }, { "4", K_4 }, { "5", K_5 }, { "6", K_6 }, { "MUL", K_MUL },
    { "DIV", K_DIV }, { "1", K_1 }, { "2", K_2 }, { "3", K_3 }, { "PLUS", K_PLUS },
    { "MINUS", K_MINUS }, { "0", K_0 }, { "DOT", K_DOT }, { "EXP10", K_EXP10 },
    { "FORMAT", K_FORMAT }, { "EXE", K_EXE }, { "AC", K_AC },
    { "PAGEUP", K_PGUP }, { "PAGEDOWN", K_PGDOWN }, { "X", K_XTT }, { "ENTER", K_EXE },
    { "+", K_PLUS }, { "-", K_MINUS }, { "*", K_MUL }, { "/", K_DIV }, { ".", K_DOT },
    { "(", K_LPAR }, { ")", K_RPAR }, { ",", K_COMMA }, { "^", K_POW },
};

static int key_code(char const *name)
{
    for(unsigned i = 0; i < sizeof keynames / sizeof *keynames; i++)
        if(!strcasecmp(keynames[i].name, name))
            return keynames[i].code;
    return -1;
}

/* One step: keys held together for hold ms, then a picture after ms more */
typedef struct {
    int keys[4], nkeys;
    int hold_ms, after_ms;
    char label[40];
} step_t;
#define MAX_STEPS 2000
static step_t steps[MAX_STEPS];
static int n_steps;
static int hold_default = 100, after_default = 300, start_ms = 800, tail_ms = 1000;

/* Timeline state */
static int cur_step = -1;           /* -1: before the first step */
static uint64_t next_event;         /* when something next happens */
static int phase;                   /* 0 = keys go down, 1 = keys go up, 2 = picture */
uint16_t keys_host_sc[6];           /* keys.c reads this (KEYS_HOST) */
uint8_t cg_remote_rows[12];
void cg_remote_poll(void) {}

static void key_set(int code, bool down)
{
    int row = code >> 4, bit = 7 - (code & 15);
    uint16_t m = (uint16_t)((1 << bit) << (8 * (row & 1)));
    if(down) keys_host_sc[row / 2] |= m;
    else keys_host_sc[row / 2] &= ~m;
}

static void snapshot(char const *label);
static int pic_index;

static void timeline_init(void)
{
    next_event = (uint64_t)start_ms * 1000;
    phase = 2;              /* the first event: the start picture */
    cur_step = -1;
}

static void event(void)
{
    if(phase == 2) {
        if(cur_step < 0)
            snapshot("start");
        else
            snapshot(steps[cur_step].label);
        cur_step++;
        if(cur_step >= n_steps) {
            if(window_mode)
                return;
            /* script over: a last look, then stop */
            next_event = now_us + (uint64_t)tail_ms * 1000;
            phase = 3;
            return;
        }
        step_t *s = &steps[cur_step];
        for(int i = 0; i < s->nkeys; i++)
            key_set(s->keys[i], true);
        if(s->nkeys)
            logp("key %s down", s->label);
        else
            logp("%s", s->label);
        phase = s->nkeys ? 1 : 2;
        next_event = now_us + (uint64_t)(s->nkeys ? s->hold_ms : s->after_ms) * 1000;
        return;
    }
    if(phase == 1) {
        step_t *s = &steps[cur_step];
        for(int i = 0; i < s->nkeys; i++)
            key_set(s->keys[i], false);
        logp("key %s up", s->label);
        phase = 2;
        next_event = now_us + (uint64_t)s->after_ms * 1000;
        return;
    }
    if(phase == 3)
        finish("still running when the script ended", 0);
}

#ifdef SIM_SDL
static void window_pump(void);
#endif

static void advance(uint64_t us)
{
    uint64_t target = now_us + us;
    while(!window_mode && next_event <= target) {
        if(next_event > now_us)
            now_us = next_event;
        event();
        if(window_mode)
            break;
    }
    now_us = target;
#ifdef SIM_SDL
    if(window_mode)
        window_pump();
#endif
}

uint32_t cg_ms(void)
{
    advance(CLOCK_READ_US);
    return (uint32_t)(now_us / 1000);
}
void cg_sleep_ms(int ms) { if(ms > 0) advance((uint64_t)ms * 1000); else advance(100); }
static int tick_ms = 4;
void cg_tick_ms(int ms) { tick_ms = ms > 0 ? ms : 4; }
void cg_idle(void) { advance((uint64_t)tick_ms * 1000); }
void cg_idle_for(int ms) { (void)ms; cg_idle(); }

//--- System (lib/sys.c) --------------------------------------------------------

bool cg_trace;
bool cg_remote = true;
bool cg_files_sandbox;

bool cg_init(void)
{
    if(did_init && once("init twice"))
        warn("cg_init() called twice");
    did_init = true;
    logp("cg_init()");
    return true;
}
void cg_quit(void)
{
    did_quit = true;
    logp("cg_quit()");
}
bool cg_power_on_start(void) { return false; }
char const *cg_os_version(void) { return "02.20.0000"; }
static size_t heap_used;
size_t cg_ram_free(void) { return heap_used < HEAP_BYTES ? HEAP_BYTES - heap_used : 0; }
uint32_t cg_image_size(void) { return 0; }
void cg_kill_chord(bool enabled) { (void)enabled; }
bool cg_remote_start(void) { return false; }
void cg_remote_stop(void) {}
bool cg_remote_connected(void) { return false; }
bool cg_remote_open(void) { return false; }
int cg_lz_unpack(uint8_t const *s, int slen, uint8_t *dst, int dmax) { (void)s; (void)slen; (void)dst; (void)dmax; return -1; }
cg_protect_t cg_protect_info(void) { cg_protect_t p = { 0 }; return p; }

/* battery.h, power.h, clock.h: the calls an add-in makes */
int cg_battery_level(void) { return 3; }
bool cg_battery_known(void) { return true; }
int cg_battery_type(void) { return 1; }
bool cg_battery_set_type(int type) { (void)type; return true; }
void (*cg_power_wake)(void);
bool cg_power_off_with(int message)
{
    (void)message;
    logp("cg_power_off(): the calculator would switch off here until ON (the sim goes on at once)");
    advance(1000000);
    return true;
}
bool cg_power_off(void) { return cg_power_off_with(1); }
static int clock_mode = CG_CLOCK_NORMAL;
void cg_clock_mode(int mode) { clock_mode = mode; logp("cg_clock_mode(%d)", mode); }
int cg_clock_get_mode(void) { return clock_mode; }
int cg_clock_level(void) { return CG_CLOCK_OS; }
bool cg_clock_known(void) { return true; }

/* Heap: about 6 MiB on the calculator; malloc fails beyond that */
void *__real_malloc(size_t n);
void *__real_calloc(size_t n, size_t m);
void *__real_realloc(void *p, size_t n);
void __real_free(void *p);
static bool heap_check(size_t add)
{
    if(heap_used + add <= HEAP_BYTES)
        return true;
    if(once("heap"))
        warn("malloc(%zu) failed: the calculator has about 6 MiB of heap and %zu bytes are in use", add, heap_used);
    return false;
}
void *__wrap_malloc(size_t n)
{
    if(!heap_check(n)) return NULL;
    void *p = __real_malloc(n);
    if(p) heap_used += malloc_usable_size(p);
    return p;
}
void *__wrap_calloc(size_t n, size_t m)
{
    if(m && n > HEAP_BYTES / m) return NULL;
    if(!heap_check(n * m)) return NULL;
    void *p = __real_calloc(n, m);
    if(p) heap_used += malloc_usable_size(p);
    return p;
}
void *__wrap_realloc(void *p, size_t n)
{
    size_t old = p ? malloc_usable_size(p) : 0;
    if(n > old && !heap_check(n - old)) return NULL;
    void *q = __real_realloc(p, n);
    if(q || !n) { heap_used -= old; heap_used += q ? malloc_usable_size(q) : 0; }
    return q;
}
void __wrap_free(void *p)
{
    if(p) heap_used -= malloc_usable_size(p);
    __real_free(p);
}

//--- Drawing (gint) -----------------------------------------------------------

static inline void px(int x, int y, int color)
{
    if(x < dwindow.left || x >= dwindow.right || y < dwindow.top || y >= dwindow.bottom)
        return;
    uint16_t *p = &vram[y * DWIDTH + x];
    if(color == C_INVERT) *p ^= 0xffff;
    else if(color >= 0) *p = (uint16_t)color;
}

struct dwindow dwindow_set(struct dwindow w)
{
    struct dwindow old = dwindow;
    if(w.left < 0) w.left = 0;
    if(w.top < 0) w.top = 0;
    if(w.right > DWIDTH) w.right = DWIDTH;
    if(w.bottom > DHEIGHT) w.bottom = DHEIGHT;
    dwindow = w;
    return old;
}

void dclear(color_t color)
{
    for(int i = 0; i < DWIDTH * DHEIGHT; i++)
        vram[i] = color;
    n_items = 0;
}

void drect(int x1, int y1, int x2, int y2, int color)
{
    if(x1 > x2) { int t = x1; x1 = x2; x2 = t; }
    if(y1 > y2) { int t = y1; y1 = y2; y2 = t; }
    if(color == C_NONE)
        return;
    if(color != C_INVERT)
        items_cover(x1, y1, x2, y2);
    for(int y = y1; y <= y2; y++)
        for(int x = x1; x <= x2; x++)
            px(x, y, color);
}

void drect_border(int x1, int y1, int x2, int y2, int fill, int bw, int border)
{
    if(x1 > x2) { int t = x1; x1 = x2; x2 = t; }
    if(y1 > y2) { int t = y1; y1 = y2; y2 = t; }
    drect(x1, y1, x2, y1 + bw - 1, border);
    drect(x1, y2 - bw + 1, x2, y2, border);
    y1 += bw;
    y2 -= bw;
    drect(x1, y1, x1 + bw - 1, y2, border);
    drect(x2 - bw + 1, y1, x2, y2, border);
    x1 += bw;
    x2 -= bw;
    if(fill != C_NONE) drect(x1, y1, x2, y2, fill);
}

void dpixel(int x, int y, int color) { px(x, y, color); }

int dgetpixel(int x, int y)
{
    if((unsigned)x >= DWIDTH || (unsigned)y >= DHEIGHT)
        return -1;
    return vram[y * DWIDTH + x];
}

void dline(int x1, int y1, int x2, int y2, int color)
{
    if(y1 == y2 || x1 == x2) {
        if(color == C_NONE) return;
        int ax = x1 < x2 ? x1 : x2, bx = x1 < x2 ? x2 : x1;
        int ay = y1 < y2 ? y1 : y2, by = y1 < y2 ? y2 : y1;
        for(int y = ay; y <= by; y++)
            for(int x = ax; x <= bx; x++)
                px(x, y, color);
        return;
    }
    /* Bresenham, stepping as gint's dline() does, so lines land on the same pixels */
    int dx = x2 - x1, dy = y2 - y1;
    int sx = (dx > 0) - (dx < 0), sy = (dy > 0) - (dy < 0);
    dx = abs(dx);
    dy = abs(dy);
    int x = x1, y = y1;
    px(x1, y1, color);
    if(dx >= dy) {
        int acc = dx >> 1;
        for(int i = 1; i < dx; i++) {
            x += sx;
            acc += dy;
            if(acc > dx) { acc -= dx; y += sy; }
            px(x, y, color);
        }
    }
    else {
        int acc = dy >> 1;
        for(int i = 1; i < dy; i++) {
            y += sy;
            acc += dx;
            if(acc > dy) { acc -= dy; x += sx; }
            px(x, y, color);
        }
    }
    px(x2, y2, color);
}

void dhline(int y, int color) { dline(dwindow.left, y, dwindow.right - 1, y, color); }
void dvline(int x, int color) { dline(x, dwindow.top, x, dwindow.bottom - 1, color); }

/* Circles and ellipses: A. Zingl's Bresenham variants
   (members.chello.at/~easyfilter/bresenham.html), in the order gint draws them */
void dcircle(int xm, int ym, int r, int fill, int border)
{
    if(r < 0 || (fill == C_NONE && border == C_NONE)) return;
    int x = -r, y = 0, err = 2 - 2 * r;
    do {
        if(fill != C_NONE) dline(xm - x, ym + y, xm + x, ym + y, fill);
        px(xm - x, ym + y, border);
        px(xm + x, ym + y, border);
        if(fill != C_NONE) dline(xm - x, ym - y, xm + x, ym - y, fill);
        px(xm + x, ym - y, border);
        px(xm - x, ym - y, border);
        r = err;
        if(r <= y) err += ++y * 2 + 1;
        if(r > x || err > y) err += ++x * 2 + 1;
    } while(x <= 0);
}

void dellipse(int x1, int y1, int x2, int y2, int fill, int border)
{
    if(fill == C_NONE && border == C_NONE) return;
    if(x1 > x2) { int t = x1; x1 = x2; x2 = t; }
    if(y1 > y2) { int t = y1; y1 = y2; y2 = t; }
    long a = x2 - x1, b = y2 - y1, b1 = b & 1;
    long dx = 4 * (1 - a) * b * b, dy = 4 * (b1 + 1) * a * a;
    long err = dx + dy + b1 * a * a, e2;
    y1 += (b + 1) / 2;
    y2 = y1 - b1;
    a = 8 * a * a;
    b1 = 8 * b * b;
    do {
        if(fill != C_NONE) dline(x1, y1, x2, y1, fill);
        px(x2, y1, border);
        px(x1, y1, border);
        if(fill != C_NONE) dline(x1, y2, x2, y2, fill);
        px(x1, y2, border);
        px(x2, y2, border);
        e2 = 2 * err;
        if(e2 <= dy) { y1++; y2--; err += (dy += a); }
        if(e2 >= dx || 2 * err > dy) { x1++; x2--; err += (dx += b1); }
    } while(x1 <= x2);
    while(y1 - y2 <= b) {
        px(x1 - 1, y1, border);
        px(x2 + 1, y1++, border);
        px(x1 - 1, y2, border);
        px(x2 + 1, y2--, border);
    }
}

/* Scanline fill with the same edge rule and rounding as gint's dpoly() */
void dpoly(int const *x, int const *y, int n, int fill, int border)
{
    if(n > 2 && fill != C_NONE) {
        int ymin = y[0], ymax = y[0];
        for(int i = 1; i < n; i++) {
            if(y[i] < ymin) ymin = y[i];
            if(y[i] > ymax) ymax = y[i];
        }
        if(ymin < dwindow.top) ymin = dwindow.top;
        if(ymax > dwindow.bottom) ymax = dwindow.bottom;
        int xs[256];
        for(int yy = ymin; yy <= ymax; yy++) {
            int k = 0;
            for(int i = 0, j = n - 1; i < n && k < 256; j = i++)
                if((y[i] < yy) != (y[j] < yy))
                    xs[k++] = x[i] + (yy - y[i]) * (x[j] - x[i]) / (y[j] - y[i]);
            for(int i = 1; i < k; i++)
                for(int j = i; j > 0 && xs[j - 1] > xs[j]; j--) { int t = xs[j]; xs[j] = xs[j - 1]; xs[j - 1] = t; }
            for(int i = 0; i + 1 < k; i += 2) {
                if(xs[i] >= dwindow.right || xs[i + 1] < dwindow.left) break;
                int l = xs[i] < dwindow.left ? dwindow.left : xs[i];
                int r = xs[i + 1] > dwindow.right ? dwindow.right : xs[i + 1];
                dline(l, yy, r, yy, fill);
            }
        }
    }
    if(n >= 2 && border != C_NONE)
        for(int i = 0; i < n; i++)
            dline(x[i], y[i], x[(i + 1) % n], y[(i + 1) % n], border);
}

//--- Text ---------------------------------------------------------------------

extern font_t font_mono;
static font_t const *cur_font;

font_t const *dfont_default(void) { return &font_mono; }
font_t const *dfont(font_t const *font)
{
    font_t const *old = cur_font ? cur_font : dfont_default();
    if(!font && once("default font"))
        logp("note: gint's own 8x9 font is drawn with font_mono here; use text() with a cg font");
    cur_font = font ? font : dfont_default();
    return old;
}

static uint32_t utf8_next(uint8_t const **sp)
{
    uint8_t const *s = *sp;
    uint8_t lead = *s++;
    while((lead >= 0x80 && lead <= 0xbf) || lead == 0xc0 || lead == 0xc1 || lead == 0xfe || lead == 0xff)
        lead = *s++;
    if(lead <= 0x7f) { *sp = s; return lead; }
    uint8_t n2 = *s ? (*s++ & 0x3f) : 0;
    if(lead <= 0xdf) { *sp = s; return ((lead & 0x1f) << 6) | n2; }
    uint8_t n3 = *s ? (*s++ & 0x3f) : 0;
    if(lead <= 0xef) { *sp = s; return ((lead & 0x0f) << 12) | (n2 << 6) | n3; }
    uint8_t n4 = *s ? (*s++ & 0x3f) : 0;
    *sp = s;
    if(lead <= 0xf7) return ((lead & 0x07) << 18) | (n2 << 12) | (n3 << 6) | n4;
    return 0x20;
}

static int glyph(font_t const *f, uint32_t cp)
{
    int lo = 0, hi = f->sim_count - 1;
    while(lo <= hi) {
        int m = (lo + hi) / 2;
        if(f->sim_codes[m] == cp) return m;
        if(f->sim_codes[m] < cp) lo = m + 1;
        else hi = m - 1;
    }
    return -1;
}

static void missing_glyph(font_t const *f, uint32_t cp)
{
    char key[64];
    snprintf(key, sizeof key, "glyph %s %x", f->name, (unsigned)cp);
    if(once(key))
        warn("%s has no character U+%04X: it is skipped (as on the calculator)", f->name, (unsigned)cp);
}

void dnsize(char const *str, int size, font_t const *f, int *w, int *h)
{
    uint8_t const *s = (void const *)str, *s0 = s;
    if(!f) f = cur_font ? cur_font : dfont_default();
    if(h) *h = f->line_height;
    if(!w) return;
    int width = 0;
    while(1) {
        uint32_t cp = utf8_next(&s);
        if(!cp || (size >= 0 && s - s0 > size)) break;
        int g = glyph(f, cp);
        if(g >= 0) width += f->sim_widths[g] + f->char_spacing;
    }
    *w = width - f->char_spacing;
}

void dsize(char const *str, font_t const *f, int *w, int *h) { dnsize(str, -1, f, w, h); }

char const *drsize(char const *str, font_t const *f, int width, int *w)
{
    uint8_t const *s = (void const *)str;
    int used = 0;
    if(!f) f = cur_font ? cur_font : dfont_default();
    while(used < width) {
        str = (void const *)s;
        uint32_t cp = utf8_next(&s);
        if(!cp) break;
        if(used > 0) used += f->char_spacing;
        int g = glyph(f, cp);
        if(g >= 0) used += f->sim_widths[g];
    }
    if(w) *w = used;
    return str;
}

#undef dtext_opt
void dtext_opt(int x, int y, int fg, int bg, int halign, int valign, char const *str, int size)
{
    font_t const *f = cur_font ? cur_font : dfont_default();
    int w, h;
    dnsize(str, size, f, &w, &h);
    if(halign == DTEXT_RIGHT) x -= w - 1;
    if(halign == DTEXT_CENTER) x -= w >> 1;
    if(valign == DTEXT_BOTTOM) y -= h - 1;
    if(valign == DTEXT_MIDDLE) y -= h >> 1;

    item_t it = { x, y, w, f->line_height, fg, "", "", false };
    snprintf(it.what, sizeof it.what, "%s", f->name);
    int n = size >= 0 && size < (int)sizeof it.text - 1 ? size : (int)sizeof it.text - 1;
    memcpy(it.text, str, strnlen(str, n));
    it.text[strnlen(str, n)] = 0;
    if(w > 0) item_add(&it);
    if(w > 0 && (x < 0 || x + w > DWIDTH || y < 0 || y + f->line_height > DHEIGHT)) {
        char key[96];
        snprintf(key, sizeof key, "off %s", it.text);
        if(once(key))
            warn("text \"%s\" at (%d, %d), %d px wide, goes past the edge of the 396 x 224 screen", it.text, x, y, w);
    }

    uint8_t const *s = (void const *)str, *s0 = s;
    int space = 0;
    while(1) {
        uint32_t cp = utf8_next(&s);
        if(!cp || (size >= 0 && s - s0 > size)) break;
        int g = glyph(f, cp);
        if(g < 0) { missing_glyph(f, cp); continue; }
        int gw = f->sim_widths[g];
        if(space && bg >= 0) drect(x, y, x + space - 1, y + f->data_height - 1, bg);
        x += space;
        uint32_t bit = f->sim_offsets[g];
        for(int yy = 0; yy < f->data_height; yy++)
            for(int xx = 0; xx < gw; xx++, bit++) {
                bool on = (f->sim_bits[bit >> 3] >> (7 - (bit & 7))) & 1;
                if(on) { if(fg != C_NONE) px(x + xx, y + yy, fg); }
                else if(bg != C_NONE) px(x + xx, y + yy, bg);
            }
        x += gw;
        space = f->char_spacing;
    }
}

void dtext(int x, int y, int fg, char const *str) { dtext_opt(x, y, fg, C_NONE, DTEXT_LEFT, DTEXT_TOP, str, -1); }

void dprint_opt(int x, int y, int fg, int bg, int halign, int valign, char const *fmt, ...)
{
    char str[256];
    va_list a;
    va_start(a, fmt);
    sim_vsnprintf(str, sizeof str, fmt, a);
    va_end(a);
    dtext_opt(x, y, fg, bg, halign, valign, str, -1);
}

void dprint(int x, int y, int fg, char const *fmt, ...)
{
    char str[256];
    va_list a;
    va_start(a, fmt);
    sim_vsnprintf(str, sizeof str, fmt, a);
    va_end(a);
    dtext_opt(x, y, fg, C_NONE, DTEXT_LEFT, DTEXT_TOP, str, -1);
}

//--- Images -------------------------------------------------------------------

void dsubimage(int x, int y, bopti_image_t const *img, int left, int top, int w, int h, int flags)
{
    (void)flags;
    if(!img || !img->data) {
        warn("dsubimage() with no image");
        return;
    }
    if(left < 0) { x -= left; w += left; left = 0; }
    if(top < 0) { y -= top; h += top; top = 0; }
    if(left + w > img->width) w = img->width - left;
    if(top + h > img->height) h = img->height - top;
    if(w <= 0 || h <= 0) return;
    item_t it = { x, y, w, h, 0, "", "", true };
    snprintf(it.what, sizeof it.what, "image");
    snprintf(it.text, sizeof it.text, "%s", img->sim_name ? img->sim_name : "?");
    if(left || top || w != img->width || h != img->height)
        snprintf(it.text + strlen(it.text), sizeof it.text - strlen(it.text), " part %d,%d", left, top);
    item_add(&it);
    uint16_t const *data = img->data;
    for(int yy = 0; yy < h; yy++)
        for(int xx = 0; xx < w; xx++) {
            int i = (top + yy) * img->width + left + xx;
            if(img->sim_alpha && !img->sim_alpha[i] && img->format != IMAGE_RGB565) continue;
            px(x + xx, y + yy, data[i]);
        }
}

void dimage(int x, int y, bopti_image_t const *img)
{
    if(!img) { warn("dimage() with no image"); return; }
    dsubimage(x, y, img, 0, 0, img->width, img->height, DIMAGE_NONE);
}

//--- Frames -------------------------------------------------------------------

void dupdate(void)
{
    file_frames = file_ops_now ? file_frames + 1 : 0;
    file_ops_now = 0;
    if(file_frames >= 10 && once("file loop"))
        warn("file calls in 10 frames in a row: a file call inside the frame loop? Each one hands the "
             "calculator to the OS for tens of ms. Read at start, write when something changes.");
    memcpy(panel, vram, sizeof panel);
    memcpy(shown, items, n_items * sizeof *items);
    n_shown = n_items;
    frames++;
    advance(DUPDATE_US);
}

void cg_update_rect(int x0, int y0, int x1, int y1)
{
    if(x0 < 0) x0 = 0;
    if(y0 < 0) y0 = 0;
    if(x1 >= DWIDTH) x1 = DWIDTH - 1;
    if(y1 >= DHEIGHT) y1 = DHEIGHT - 1;
    for(int y = y0; y <= y1; y++)
        memcpy(&panel[y * DWIDTH + x0], &vram[y * DWIDTH + x0], (x1 - x0 + 1) * 2);
    memcpy(shown, items, n_items * sizeof *items);
    n_shown = n_items;
    advance(1000);
}

//--- PNG ----------------------------------------------------------------------

static uint32_t crc_table[256];
static uint32_t crc(uint32_t c, uint8_t const *p, size_t n)
{
    if(!crc_table[1])
        for(uint32_t i = 0; i < 256; i++) {
            uint32_t k = i;
            for(int j = 0; j < 8; j++) k = (k & 1) ? 0xedb88320 ^ (k >> 1) : k >> 1;
            crc_table[i] = k;
        }
    c ^= 0xffffffff;
    while(n--) c = crc_table[(c ^ *p++) & 0xff] ^ (c >> 8);
    return c ^ 0xffffffff;
}

static void be32(uint8_t *p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }

static void chunk(FILE *f, char const *type, uint8_t const *data, uint32_t n)
{
    uint8_t h[8];
    be32(h, n);
    memcpy(h + 4, type, 4);
    fwrite(h, 1, 8, f);
    if(n) fwrite(data, 1, n, f);
    uint32_t c = crc(0, (uint8_t const *)type, 4);
    if(n) c = crc(c, data, n);
    be32(h, c);
    fwrite(h, 1, 4, f);
}

static void write_png(char const *path, uint16_t const *fb)
{
    int stride = DWIDTH * 3 + 1;
    size_t raw_n = (size_t)stride * DHEIGHT;
    uint8_t *raw = __real_malloc(raw_n);
    for(int y = 0; y < DHEIGHT; y++) {
        uint8_t *r = raw + y * stride;
        *r++ = 0;
        for(int x = 0; x < DWIDTH; x++) {
            uint16_t c = fb[y * DWIDTH + x];
            int R = (c >> 11) & 31, G = (c >> 5) & 63, B = c & 31;
            *r++ = (R << 3) | (R >> 2);
            *r++ = (G << 2) | (G >> 4);
            *r++ = (B << 3) | (B >> 2);
        }
    }
#ifdef SIM_ZLIB
    uLongf zn = compressBound(raw_n);
    uint8_t *z = __real_malloc(zn);
    compress2(z, &zn, raw, raw_n, 9);
#else
    /* stored deflate blocks */
    size_t zn = 2 + raw_n + 5 * (raw_n / 65535 + 1) + 4;
    uint8_t *z = __real_malloc(zn), *q = z;
    *q++ = 0x78; *q++ = 0x01;
    uint32_t a = 1, b = 0;
    for(size_t i = 0; i < raw_n; i++) { a = (a + raw[i]) % 65521; b = (b + a) % 65521; }
    for(size_t off = 0; off < raw_n; ) {
        size_t n = raw_n - off > 65535 ? 65535 : raw_n - off;
        *q++ = off + n == raw_n;
        *q++ = n & 0xff; *q++ = n >> 8; *q++ = ~n & 0xff; *q++ = (~n >> 8) & 0xff;
        memcpy(q, raw + off, n);
        q += n; off += n;
    }
    be32(q, (b << 16) | a);
    q += 4;
    zn = q - z;
#endif
    FILE *f = fopen(path, "wb");
    if(!f) { printf("can't write %s\n", path); __real_free(raw); __real_free(z); return; }
    fwrite("\x89PNG\r\n\x1a\n", 1, 8, f);
    uint8_t ihdr[13];
    be32(ihdr, DWIDTH);
    be32(ihdr + 4, DHEIGHT);
    ihdr[8] = 8; ihdr[9] = 2; ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0;
    chunk(f, "IHDR", ihdr, 13);
    chunk(f, "IDAT", z, (uint32_t)zn);
    chunk(f, "IEND", NULL, 0);
    fclose(f);
    __real_free(raw);
    __real_free(z);
}

static void log_screen(void)
{
    if(!log_file) return;
    for(int i = 0; i < n_shown; i++) {
        item_t *t = &shown[i];
        if(t->image)
            fprintf(log_file, "           image %-14s at %d,%d  %dx%d\n", t->text, t->x, t->y, t->w, t->h);
        else
            fprintf(log_file, "           text  %-9s at %d,%d  %dx%d  #%04X  \"%s\"\n",
                t->what, t->x, t->y, t->w, t->h, t->color & 0xffff, t->text);
    }
}

static void snapshot(char const *label)
{
    char name[96], path[1200];
    if(label) {
        char clean[40];
        int j = 0;
        for(int i = 0; label[i] && j < 30; i++)
            clean[j++] = isalnum((unsigned char)label[i]) ? label[i] : '_';
        clean[j] = 0;
        snprintf(name, sizeof name, "%02d-%s.png", pic_index++, clean);
    }
    else snprintf(name, sizeof name, "final.png");
    logp("screen %s  (frame %ld)", name, frames);
    log_screen();
    if(frames == 0 && label && once("noframe"))
        warn("nothing on the screen yet: the add-in hasn't called dupdate()");
    if(label && !frames_all)
        return;
    snprintf(path, sizeof path, "%s/%s", out_dir, name);
    write_png(path, panel);
}

//--- Files (lib/files.c) -------------------------------------------------------

#define ERR_NAME    -100
#define ERR_ARG     -102
#define ERR_SAVE    -110
#define ERR_TOOBIG  -111

static bool valid_83(char const *name, bool folder)
{
    int base = 0, ext = -1;
    if(!name) return false;
    for(char const *c = name; *c; c++) {
        if(*c == '.') {
            if(folder || ext >= 0 || base == 0) return false;
            ext = 0;
            continue;
        }
        bool ok = isalnum((unsigned char)*c) || *c == '_' || *c == '-';
        if(!ok) return false;
        if(ext >= 0) { if(++ext > 3) return false; }
        else if(++base > 8) return false;
    }
    return base > 0 && ext != 0;
}

static bool valid_name(char const *name)
{
    if(!name) return false;
    char const *sep = strchr(name, '\\');
    if(!sep) return valid_83(name, false);
    char folder[9];
    int n = (int)(sep - name);
    if(n < 1 || n > 8 || strchr(sep + 1, '\\')) return false;
    memcpy(folder, name, n);
    folder[n] = 0;
    return valid_83(folder, true) && valid_83(sep + 1, false);
}

/* Every file call: time passes and it's logged */
static bool file_op(char const *what, char const *name)
{
    advance(FILE_OP_US);
    file_ops_now++;
    if(!valid_name(name)) {
        logp("%s \"%s\": refused, not an 8.3 name (-100)", what, name ? name : "(null)");
        if(once("bad name"))
            warn("file name \"%s\" is not 8.3 (at most 8 letters/digits/_/-, a dot, at most 3 more)", name ? name : "(null)");
        return false;
    }
    return true;
}

/* Path in the sandbox; the calculator's names are case-insensitive */
static void file_path(char const *name, char *out, int size)
{
    char want[32];
    snprintf(want, sizeof want, "%s", name);
    char *sep = strchr(want, '\\');
    char dir[1100];
    snprintf(dir, sizeof dir, "%s", files_dir);
    char const *leaf = want;
    if(sep) {
        *sep = 0;
        DIR *d = opendir(files_dir);
        char found[300] = "";
        struct dirent *e;
        while(d && (e = readdir(d)))
            if(!strcasecmp(e->d_name, want)) snprintf(found, sizeof found, "%s", e->d_name);
        if(d) closedir(d);
        snprintf(dir, sizeof dir, "%s/%s", files_dir, found[0] ? found : want);
        leaf = sep + 1;
    }
    DIR *d = opendir(dir);
    struct dirent *e;
    while(d && (e = readdir(d)))
        if(!strcasecmp(e->d_name, leaf)) {
            snprintf(out, size, "%s/%s", dir, e->d_name);
            closedir(d);
            return;
        }
    if(d) closedir(d);
    snprintf(out, size, "%s/%s", dir, leaf);
}

static long fsize_of(char const *path)
{
    struct stat st;
    if(stat(path, &st) || !S_ISREG(st.st_mode)) return -1;
    return st.st_size;
}

int file_size(char const *name)
{
    if(!file_op("file_size", name)) return ERR_NAME;
    char p[1400];
    file_path(name, p, sizeof p);
    long n = fsize_of(p);
    logp("file_size \"%s\" = %ld", name, n);
    return (int)n;
}

int file_read_part(char const *name, int offset, void *buf, int size)
{
    if(!buf || offset < 0 || size < 0) return ERR_ARG;
    if(!file_op("file_read", name)) return ERR_NAME;
    char p[1400];
    file_path(name, p, sizeof p);
    FILE *f = fopen(p, "rb");
    if(!f) { logp("file_read \"%s\": no such file (-1)", name); return -1; }
    fseek(f, offset, SEEK_SET);
    int n = (int)fread(buf, 1, size, f);
    fclose(f);
    logp("file_read \"%s\" at %d: %d bytes", name, offset, n);
    return n;
}

int file_read(char const *name, void *buf, int max)
{
    if(!buf || max < 0) return ERR_ARG;
    if(max == 0) return 0;
    return file_read_part(name, 0, buf, max);
}

int file_write(char const *name, void const *data, int size)
{
    if(size < 0 || (size > 0 && !data)) return ERR_ARG;
    if(!file_op("file_write", name)) return ERR_NAME;
    char p[1400];
    file_path(name, p, sizeof p);
    FILE *f = fopen(p, "wb");
    if(!f) { logp("file_write \"%s\": can't create (%s)", name, strerror(errno)); return -1; }
    fwrite(data, 1, size, f);
    if(size & 1) fputc(0, f);            /* the OS writes even sizes only */
    fclose(f);
    logp("file_write \"%s\": %d bytes", name, (size + 1) & ~1);
    return 0;
}

int file_write_part(char const *name, int offset, void const *data, int size, int total)
{
    if(size < 0 || offset < 0 || total < offset + size) return ERR_ARG;
    if(!file_op("file_write_part", name)) return ERR_NAME;
    char p[1400];
    file_path(name, p, sizeof p);
    FILE *f = fopen(p, offset ? "r+b" : "wb");
    if(!f) return -1;
    if(offset == 0) {
        static uint8_t const zero[256];
        for(int left = (total + 1) & ~1; left > 0; left -= 256)
            fwrite(zero, 1, left < 256 ? left : 256, f);
    }
    fseek(f, offset, SEEK_SET);
    fwrite(data, 1, size, f);
    fclose(f);
    logp("file_write_part \"%s\" at %d: %d bytes", name, offset, size);
    return 0;
}

int file_delete(char const *name)
{
    if(!file_op("file_delete", name)) return ERR_NAME;
    char p[1400];
    file_path(name, p, sizeof p);
    int rc = remove(p) ? -1 : 0;
    logp("file_delete \"%s\" = %d", name, rc);
    return rc;
}

int file_mkdir(char const *name)
{
    advance(FILE_OP_US);
    if(!valid_83(name, true)) return ERR_NAME;
    char p[1400];
    snprintf(p, sizeof p, "%s/%s", files_dir, name);
    mkdir(p, 0755);
    logp("file_mkdir \"%s\"", name);
    return 0;
}

static bool match(char const *pat, char const *s)
{
    if(!*pat) return !*s;
    if(*pat == '*') return match(pat + 1, s) || (*s && match(pat, s + 1));
    return *s && tolower((unsigned char)*pat) == tolower((unsigned char)*s) && match(pat + 1, s + 1);
}

int file_list(char const *pattern, file_entry_t *out, int max)
{
    advance(FILE_OP_US);
    int n = 0;
    DIR *d = opendir(files_dir);
    struct dirent *e;
    while(d && (e = readdir(d)) && n < max) {
        char p[1400];
        snprintf(p, sizeof p, "%s/%s", files_dir, e->d_name);
        long sz = fsize_of(p);
        /* as lib/files.c: MPM's filter, so files under 0x7002 bytes are left out */
        if(sz < 0x7002 || !match(pattern, e->d_name) || strlen(e->d_name) > 15) continue;
        snprintf(out[n].name, sizeof out[n].name, "%s", e->d_name);
        out[n].size = (uint32_t)sz;
        n++;
    }
    if(d) closedir(d);
    logp("file_list \"%s\": %d", pattern, n);
    return n;
}

/* Saves: lib/files.c's format. The header is big-endian as on the calculator;
   the add-in's own data is in the PC's byte order. */
typedef struct { char magic[4]; uint32_t size; uint32_t sum; } save_head_t;

static uint32_t checksum(uint8_t const *p, int n)
{
    uint32_t a = 1, b = 0;   /* Adler-32, as lib/files.c */
    for(int i = 0; i < n; i++) {
        a = (a + p[i]) % 65521;
        b = (b + a) % 65521;
    }
    return (b << 16) | a;
}

int save_write(char const *name, void const *data, int size)
{
    if(size < 0 || (size > 0 && !data)) return ERR_ARG;
    int total = (int)sizeof(save_head_t) + size;
    uint8_t *buf = __real_malloc(total + 1);
    save_head_t head = { { 'C', 'G', 'S', 'V' }, __builtin_bswap32((uint32_t)size), __builtin_bswap32(checksum(data, size)) };
    memcpy(buf, &head, sizeof head);
    memcpy(buf + sizeof head, data, size);
    int rc = file_write(name, buf, total);
    __real_free(buf);
    return rc;
}

int save_read(char const *name, void *out, int max)
{
    if(!out || max < 0) return ERR_ARG;
    int total = (int)sizeof(save_head_t) + max + 1;
    uint8_t *buf = __real_malloc(total);
    int rc = file_read(name, buf, total);
    if(rc >= 0) {
        save_head_t head;
        if(rc < (int)sizeof head) rc = ERR_SAVE;
        else {
            memcpy(&head, buf, sizeof head);
            head.size = __builtin_bswap32(head.size);
            head.sum = __builtin_bswap32(head.sum);
            int have = rc - (int)sizeof head;
            if(memcmp(head.magic, "CGSV", 4)) rc = ERR_SAVE;
            else if(head.size > (uint32_t)max) rc = ERR_TOOBIG;
            else if((int)head.size > have || checksum(buf + sizeof head, head.size) != head.sum) rc = ERR_SAVE;
            else { memcpy(out, buf + sizeof head, head.size); rc = (int)head.size; }
        }
    }
    __real_free(buf);
    return rc;
}

//--- Interactive window (SDL2, optional) ---------------------------------------

#ifdef SIM_SDL
static SDL_Window *win;
static SDL_Renderer *ren;
static SDL_Texture *tex;
static uint64_t wall0;
static int zoom = 2;

static int sdl_key(SDL_Keycode k)
{
    switch(k) {
    case SDLK_UP: return K_UP;          case SDLK_DOWN: return K_DOWN;
    case SDLK_LEFT: return K_LEFT;      case SDLK_RIGHT: return K_RIGHT;
    case SDLK_RETURN: return K_EXE;     case SDLK_KP_ENTER: return K_EXE;
    case SDLK_ESCAPE: return K_BACK;    case SDLK_BACKSPACE: return K_DEL;
    case SDLK_SPACE: return K_OK;       case SDLK_LSHIFT: return K_SHIFT;
    case SDLK_TAB: return K_ALPHA;      case SDLK_DELETE: return K_AC;
    case SDLK_HOME: return K_HOME;      case SDLK_PAGEUP: return K_PGUP;
    case SDLK_PAGEDOWN: return K_PGDOWN;
    case SDLK_0: case SDLK_KP_0: return K_0;  case SDLK_1: case SDLK_KP_1: return K_1;
    case SDLK_2: case SDLK_KP_2: return K_2;  case SDLK_3: case SDLK_KP_3: return K_3;
    case SDLK_4: case SDLK_KP_4: return K_4;  case SDLK_5: case SDLK_KP_5: return K_5;
    case SDLK_6: case SDLK_KP_6: return K_6;  case SDLK_7: case SDLK_KP_7: return K_7;
    case SDLK_8: case SDLK_KP_8: return K_8;  case SDLK_9: case SDLK_KP_9: return K_9;
    case SDLK_PERIOD: return K_DOT;     case SDLK_PLUS: case SDLK_KP_PLUS: return K_PLUS;
    case SDLK_MINUS: case SDLK_KP_MINUS: return K_MINUS;
    case SDLK_ASTERISK: case SDLK_KP_MULTIPLY: return K_MUL;
    case SDLK_SLASH: case SDLK_KP_DIVIDE: return K_DIV;
    case SDLK_LEFTPAREN: return K_LPAR; case SDLK_RIGHTPAREN: return K_RPAR;
    case SDLK_COMMA: return K_COMMA;    case SDLK_x: return K_XTT;
    case SDLK_s: return K_SIN;          case SDLK_c: return K_COS;  case SDLK_t: return K_TAN;
    case SDLK_F1: return K_SETTINGS;    case SDLK_F2: return K_TOOLS;
    case SDLK_F3: return K_VARIABLE;    case SDLK_F4: return K_CATALOG;
    default: return -1;
    }
}

static void window_pump(void)
{
    uint64_t wall = SDL_GetTicks64() * 1000 - wall0;
    if(now_us > wall)
        SDL_Delay((uint32_t)((now_us - wall) / 1000));
    static uint64_t last_draw;
    SDL_Event e;
    while(SDL_PollEvent(&e)) {
        if(e.type == SDL_QUIT) finish("window closed", 0);
        if((e.type == SDL_KEYDOWN && !e.key.repeat) || e.type == SDL_KEYUP) {
            if(e.key.keysym.sym == SDLK_F12 && e.type == SDL_KEYDOWN) {
                char label[16];
                snprintf(label, sizeof label, "F12");
                snapshot(label);
                continue;
            }
            int k = sdl_key(e.key.keysym.sym);
            if(k >= 0) key_set(k, e.type == SDL_KEYDOWN);
        }
    }
    if(now_us - last_draw > 16000) {
        last_draw = now_us;
        SDL_UpdateTexture(tex, NULL, panel, DWIDTH * 2);
        SDL_RenderCopy(ren, tex, NULL, NULL);
        SDL_RenderPresent(ren);
    }
}

static void window_open(void)
{
    SDL_Init(SDL_INIT_VIDEO);
    win = SDL_CreateWindow("CG100 sim", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, DWIDTH * zoom, DHEIGHT * zoom, 0);
    ren = SDL_CreateRenderer(win, -1, 0);
    tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING, DWIDTH, DHEIGHT);
    wall0 = SDL_GetTicks64() * 1000;
}
#endif

//--- Running ------------------------------------------------------------------

static volatile uint64_t watch_last;
static volatile int watch_still, wall_s, wall_limit = 120;

static void finish(char const *how, int code)
{
    static int finishing;
    if(finishing++) _exit(code);
    logp("end: %s", how);
    snapshot(NULL);
    if(!did_init)
        warn("cg_init() was never called: main() must start with  if(!cg_init()) return 1;");
    printf("%s after %.2f s (virtual), %ld frames. Pictures and log.txt in %s/\n", how, now_us / 1e6, frames, out_dir);
    if(warnings)
        printf("%d warning%s (above, and in log.txt).\n", warnings, warnings > 1 ? "s" : "");
    if(log_file) fclose(log_file);
    fflush(stdout);
    _exit(code ? code : (warnings ? 2 : 0));
}

static void on_alarm(int sig)
{
    (void)sig;
    wall_s++;
    if(now_us == watch_last) watch_still++;
    else watch_still = 0;
    watch_last = now_us;
    if(watch_still >= 5) {
        warn("the add-in ran 5 s without sleeping, reading keys or sending a frame: an endless loop? "
             "On the calculator it would freeze (hold SHIFT + 7 + 3 + AC for 2 s to get out).");
        finish("stopped: stuck", 3);
    }
    if(window_mode) return;
    if(wall_s >= wall_limit) {
        warn("still running after %d s of real time", wall_limit);
        finish("stopped: too slow", 3);
    }
}

/* AddressSanitizer / UBSan: a crash the calculator would also have */
void __sanitizer_set_death_callback(void (*cb)(void));
static void on_death(void)
{
    printf("CRASH: the add-in did something that crashes or corrupts memory on the calculator. "
           "The report above names the file and line.\n");
    logp("CRASH (see the sanitizer report on stderr)");
    snapshot(NULL);
    if(log_file) fclose(log_file);
}
const char *__asan_default_options(void) { return "detect_leaks=0:abort_on_error=0:halt_on_error=1:print_summary=1"; }
const char *__ubsan_default_options(void) { return "halt_on_error=1:print_stacktrace=1"; }

/* type:TEXT: the key that carries each character (CASIO's ALPHA letters, digits, . , ( ) + - etc).
   Only those keys: ALPHA, SHIFT or a mode key are up to the script, as the add-in wants them. */
static int type_key(char c)
{
    static char const letters[26][7] = { "X", "FRAC", "SQRT", "POW", "SQUARE", "EXP", "COMMA",
        "SIN", "COS", "TAN", "LPAR", "RPAR", "7", "8", "9", "4", "5", "6", "MUL", "DIV",
        "1", "2", "3", "PLUS", "MINUS", "0" };
    if(c >= 'a' && c <= 'z') c -= 32;
    if(c >= 'A' && c <= 'Z') return key_code(letters[c - 'A']);
    if(c >= '0' && c <= '9') { char d[2] = { c, 0 }; return key_code(d); }
    switch(c) {
        case '.': case '_': return K_DOT;
        case ',': return K_COMMA;
        case '(': return K_LPAR;
        case ')': return K_RPAR;
        case '+': return K_PLUS;
        case '-': return K_MINUS;
        case '*': return K_MUL;
        case '/': return K_DIV;
        case '^': return K_POW;
    }
    return -1;
}

static void parse_keys(char const *script)
{
    char buf[8192];
    snprintf(buf, sizeof buf, "%s", script);
    for(char *tok = strtok(buf, " \t\n,"); tok; tok = strtok(NULL, " \t\n,")) {
        if(tok[0] == '#') {
            /* comment: skip to end of line is not possible with strtok; stop at '#' words */
            continue;
        }
        if(n_steps >= MAX_STEPS) break;
        step_t *s = &steps[n_steps];
        memset(s, 0, sizeof *s);
        s->hold_ms = hold_default;
        s->after_ms = after_default;
        int rep = 1;
        char *x = strrchr(tok, 'x');
        if(x && x > tok && x[1] && strspn(x + 1, "0123456789") == strlen(x + 1) && strchr(tok, ':') == NULL) {
            rep = atoi(x + 1);
            *x = 0;
        }
        /* gap:N / hold:N change the times for the steps after them */
        if(!strncasecmp(tok, "gap:", 4)) { after_default = atoi(tok + 4); continue; }
        if(!strncasecmp(tok, "hold:", 5)) { hold_default = atoi(tok + 5); continue; }
        if(!strncasecmp(tok, "type:", 5)) {
            for(char const *c = tok + 5; *c && n_steps < MAX_STEPS; c++) {
                int code = type_key(*c);
                if(code < 0) { printf("type: can't type '%c' (letters, digits, and . _ , ( ) + - * / ^; _ is the DOT key, a space on CASIO's letter keys)\n", *c); exit(5); }
                s = &steps[n_steps++];
                memset(s, 0, sizeof *s);
                s->hold_ms = hold_default;
                s->after_ms = after_default;
                s->keys[s->nkeys++] = code;
                snprintf(s->label, sizeof s->label, "type %c", *c);
            }
            continue;
        }
        if(!strncasecmp(tok, "wait:", 5) || !strncasecmp(tok, "sleep:", 6)) {
            s->after_ms = atoi(strchr(tok, ':') + 1);
            snprintf(s->label, sizeof s->label, "wait %d ms", s->after_ms);
            n_steps++;
            continue;
        }
        char *colon = strchr(tok, ':');
        if(colon) { s->hold_ms = atoi(colon + 1); *colon = 0; }
        snprintf(s->label, sizeof s->label, "%s", tok);
        char *save, *k = strtok_r(tok, "+", &save);
        bool bad = false;
        if(!strcmp(s->label, "+")) { s->keys[s->nkeys++] = K_PLUS; k = NULL; }
        while(k && s->nkeys < 4) {
            int code = key_code(k);
            if(code < 0) { printf("unknown key \"%s\" in the key script. Names: UP DOWN LEFT RIGHT EXE OK BACK AC DEL SHIFT ALPHA 0-9 PLUS MINUS MUL DIV DOT SIN COS TAN X LPAR RPAR POW SQUARE SQRT FRAC EXP EXP10 COMMA HOME SETTINGS TOOLS VARIABLE CATALOG PGUP PGDOWN FORMAT ON; wait:500; RIGHT:1500 (held); RIGHTx5 (5 times); type:CuSO4 (the keys for those letters and digits)\n", k); bad = true; break; }
            s->keys[s->nkeys++] = code;
            k = strtok_r(NULL, "+", &save);
        }
        if(bad) exit(5);
        for(int i = 1; i < rep && n_steps + i < MAX_STEPS; i++) steps[n_steps + i] = *s;
        n_steps += rep < 1 ? 1 : rep;
    }
}

static char const *keyfile_text(char const *path)
{
    static char buf[16384];
    FILE *f = fopen(path, "r");
    if(!f) { printf("can't read %s\n", path); exit(5); }
    int n = 0, c;
    bool comment = false;
    while((c = fgetc(f)) != EOF && n < (int)sizeof buf - 1) {
        if(c == '#') comment = true;
        if(c == '\n') comment = false;
        if(!comment) buf[n++] = (char)c;
    }
    buf[n] = 0;
    fclose(f);
    return buf;
}

static void usage(void)
{
    printf("sim [--keys \"RIGHT RIGHT EXE\"] [--keyfile F] [--out DIR] [--files DIR] [--final-only]\n"
           "    [--hold MS] [--gap MS] [--start MS] [--tail MS] [--timeout S] [--window]\n");
}

int main(int argc, char **argv)
{
    char const *keys = NULL, *files = NULL;
    for(int i = 1; i < argc; i++) {
        char const *a = argv[i], *v = i + 1 < argc ? argv[i + 1] : NULL;
        if(!strcmp(a, "--keys") && v) { keys = v; i++; }
        else if(!strcmp(a, "--keyfile") && v) { keys = keyfile_text(v); i++; }
        else if(!strcmp(a, "--out") && v) { out_dir = v; i++; }
        else if(!strcmp(a, "--files") && v) { files = v; i++; }
        else if(!strcmp(a, "--hold") && v) { hold_default = atoi(v); i++; }
        else if(!strcmp(a, "--gap") && v) { after_default = atoi(v); i++; }
        else if(!strcmp(a, "--start") && v) { start_ms = atoi(v); i++; }
        else if(!strcmp(a, "--tail") && v) { tail_ms = atoi(v); i++; }
        else if(!strcmp(a, "--timeout") && v) { wall_limit = atoi(v); i++; }
        else if(!strcmp(a, "--final-only")) frames_all = false;
        else if(!strcmp(a, "--window")) window_mode = true;
        else { usage(); return 5; }
    }
    if(keys) parse_keys(keys);

    mkdir(out_dir, 0755);
    snprintf(files_dir, sizeof files_dir, "%s", files ? files : "");
    if(!files) snprintf(files_dir, sizeof files_dir, "%s/files", out_dir);
    mkdir(files_dir, 0755);
    char p[1200];
    snprintf(p, sizeof p, "%s/log.txt", out_dir);
    log_file = fopen(p, "w");
    /* old pictures would mislead */
    DIR *d = opendir(out_dir);
    struct dirent *e;
    while(d && (e = readdir(d))) {
        size_t n = strlen(e->d_name);
        if(n > 4 && !strcmp(e->d_name + n - 4, ".png")) {
            snprintf(p, sizeof p, "%s/%s", out_dir, e->d_name);
            remove(p);
        }
    }
    if(d) closedir(d);

    if(log_file) {
        fprintf(log_file, "CG100 SDK simulator. Virtual time in seconds. Screens list what is on them:\n"
            "text <font> at x,y  WxH  #colour \"string\"; image <name> at x,y WxH.\n"
            "Simulated only: not a test on a calculator.\nkeys: %s\nfiles: %s\n\n", keys ? keys : "(none)", files_dir);
    }
    __sanitizer_set_death_callback(on_death);
    signal(SIGALRM, on_alarm);
    struct itimerval it = { { 1, 0 }, { 1, 0 } };
    setitimer(ITIMER_REAL, &it, NULL);

    if(window_mode) {
#ifdef SIM_SDL
        window_open();
#else
        printf("This sim was built without SDL2 (install libsdl2-dev and build again for --window).\n");
        return 5;
#endif
    }
    timeline_init();
    dclear(C_WHITE);
    memcpy(panel, vram, sizeof panel);
    logp("start");
    int rc = cg_addin_main();
    char how[96];
    snprintf(how, sizeof how, "quit: main() returned %d", rc);
    if(!did_quit && did_init)
        warn("main() returned without calling cg_quit() first");
    finish(how, 0);
}
