/* cg: keyboard. Raw matrix reads only (see cg.h for why). */
#include "cg.h"

#include <string.h>

/* Six 16-bit words; word i holds row 2i+1 (high byte) and row 2i (low byte);
   bit c of a row is column c. Reading has no side effect.
   KEYS_HOST: a host build for tests (cgos/tests/inp1keys.c gives the matrix). */
#ifdef KEYS_HOST
extern uint16_t keys_host_sc[6];
#define KEYSC keys_host_sc
#else
#define KEYSC ((volatile uint16_t *)0xa44b0000)
#endif

/* INP1, EZ2: auto-repeat as Casio's OS 02.20 does it (cg.h: KEY_REPEAT_FIRST_MS / NEXT_MS).
   Only the four cursor keys repeat (and DEL when key_del_repeats is set: KEYS1); DEL, a digit, EXE, OK or a menu key held down
   gives one press. A scan that comes more than KEY_STALL_MS after the one
   before means the program was busy (a solve, a plot, a file write): a key
   held through it starts its repeat delay again from now instead of firing at
   once, and a key pressed and let go while it was busy is never seen, so
   nothing is replayed after a stall. */
static uint8_t g_now[12], g_prev[12];
static int g_rep_code = -1;
static uint32_t g_rep_at;
static bool g_rep_fire, g_rep_started;
static uint32_t g_rep_down;     /* EZ2: when the repeating key went down */
static bool g_last_rep;         /* EZ2: the last key handed out was a repeat */
static uint32_t g_last_scan;
static bool g_scanned;

/* KEYS1: DEL repeats too while this is set (CG100+'s extras: holding DEL deletes on,
   as before EZ2; with them off, DEL is the OS's single press) */
bool key_del_repeats;

bool key_repeats(int code)
{
    return code == K_UP || code == K_DOWN || code == K_LEFT || code == K_RIGHT
        || (code == K_DEL && key_del_repeats);
}

/* remote.c: keys held from the laptop, and the poll that updates them */
extern uint8_t cg_remote_rows[12];
void cg_remote_poll(void);

static void scan(uint8_t rows[12])
{
    cg_remote_poll();
    for(int i = 0; i < 6; i++) {
        uint16_t w = KEYSC[i];
        rows[2 * i] = (w & 0xff) | cg_remote_rows[2 * i];
        rows[2 * i + 1] = (w >> 8) | cg_remote_rows[2 * i + 1];
    }
}

static bool in(uint8_t const rows[12], int code)
{
    int row = code >> 4, col = 7 - (code & 15);
    if(code < 0 || row > 11 || col < 0 || col > 7)
        return false;
    return (rows[row] >> col) & 1;
}

void keys_update(void)
{
    memcpy(g_prev, g_now, sizeof g_now);
    scan(g_now);

    int pressed = key_any_pressed();
    uint32_t now = cg_ms();
    bool stalled = g_scanned && (int32_t)(now - g_last_scan) > KEY_STALL_MS;
    g_last_scan = now;
    g_scanned = true;
    g_rep_fire = false;
    if(pressed >= 0) {
        g_rep_code = key_repeats(pressed) ? pressed : -1;
        g_rep_at = now + KEY_REPEAT_FIRST_MS;
        g_rep_started = false;
        g_rep_down = now;
    }
    else if(g_rep_code >= 0) {
        if(!in(g_now, g_rep_code))
            g_rep_code = -1;
        else if(stalled)
            /* busy: no catch-up; the wait starts again (shorter once repeating) */
            g_rep_at = now + (g_rep_started ? KEY_REPEAT_NEXT_MS : KEY_REPEAT_FIRST_MS);
        else if((int32_t)(now - g_rep_at) >= 0) {
            g_rep_fire = true;
            g_rep_started = true;
            /* EZ2: the next one KEY_REPEAT_NEXT_MS after this one was due, so that a
               16 ms scan keeps 50 ms on average; from now if it is that far behind */
            g_rep_at += KEY_REPEAT_NEXT_MS;
            if((int32_t)(now - g_rep_at) >= 0) g_rep_at = now + KEY_REPEAT_NEXT_MS;
        }
    }
}

bool key_down(int code)
{
    return in(g_now, code);
}

bool key_pressed(int code)
{
    return in(g_now, code) && !in(g_prev, code);
}

bool key_released(int code)
{
    return !in(g_now, code) && in(g_prev, code);
}

bool key_repeat(int code)
{
    return key_pressed(code) || (g_rep_fire && code == g_rep_code);
}

int key_any_pressed(void)
{
    for(int row = 0; row < 12; row++) {
        uint8_t fresh = g_now[row] & ~g_prev[row];
        if(!fresh)
            continue;
        for(int col = 0; col < 8; col++)
            if((fresh >> col) & 1)
                return (row << 4) | (7 - col);
    }
    return -1;
}

bool key_any_down(void)
{
    uint8_t rows[12];
    scan(rows);
    for(int i = 0; i < 12; i++)
        if(rows[i])
            return true;
    return false;
}

int key_held_ms(void)
{
    return g_last_rep ? (int)(cg_ms() - g_rep_down) : 0;
}

/* GINT1: the key waits sleep with cg_idle_for() on the CG100+ gint (GINT_CU):
   until the timeout or the held key's next repeat, whichever is first; with
   neither, until a key (cg_idle_for() polls while a key is held). Elsewhere
   one tick at a time, as before. */
#if defined(GINT_CU) || defined(KEYS_TICKLESS)
static int key_sleep_ms(int left)
{
    if(g_rep_code >= 0) {
        int r = (int)(g_rep_at - cg_ms());
        if(r < 0) r = 0;
        if(left < 0 || r < left) left = r;
    }
    return left;
}
#define KEY_IDLE(left) cg_idle_for(key_sleep_ms(left))
#else
#define KEY_IDLE(left) cg_idle()
#endif

int key_wait_timeout(int ms)
{
    uint32_t t0 = cg_ms();
    while(1) {
        keys_update();
        int code = key_any_pressed();
        g_last_rep = false;
        if(code >= 0)
            return code;
        if(g_rep_fire) {
            g_last_rep = true;
            return g_rep_code;
        }
        int gone = (int)(cg_ms() - t0);
        if(gone >= ms)
            return -1;
        KEY_IDLE(ms - gone);   /* BAT1: asleep until the clock's next tick (GINT1: or the deadline) */
    }
}

int key_wait(void)
{
    while(1) {
        keys_update();
        int code = key_any_pressed();
        g_last_rep = false;
        if(code >= 0)
            return code;
        if(g_rep_fire) {
            g_last_rep = true;
            return g_rep_code;
        }
        KEY_IDLE(-1);
    }
}

void key_wait_release(void)
{
    /* Three clean scans in a row; bounded so a stuck key cannot hang us. */
    int clean = 0;
    for(int polls = 0; polls < 300 && clean < 3; polls++) {
        clean = key_any_down() ? 0 : clean + 1;
        cg_sleep_ms(10);
    }
    scan(g_now);
    memcpy(g_prev, g_now, sizeof g_now);
    g_rep_code = -1;
}

char const *key_name(int code)
{
    static struct { uint8_t code; char const *name; } const names[] = {
        { K_ON, "ON" }, { K_HOME, "HOME" }, { K_PREVTAB, "PREV TAB" }, { K_UP, "UP" },
        { K_NEXTTAB, "NEXT TAB" }, { K_PGUP, "PAGE UP" }, { K_SETTINGS, "SETTINGS" },
        { K_BACK, "BACK" }, { K_LEFT, "LEFT" }, { K_OK, "OK" }, { K_RIGHT, "RIGHT" },
        { K_PGDOWN, "PAGE DOWN" }, { K_SHIFT, "SHIFT" }, { K_ALPHA, "ALPHA" },
        { K_VARIABLE, "VARIABLE" }, { K_DOWN, "DOWN" }, { K_CATALOG, "CATALOG" },
        { K_TOOLS, "TOOLS" }, { K_XTT, "x" }, { K_FRAC, "FRACTION" }, { K_SQRT, "√" },
        { K_POW, "^" }, { K_SQUARE, "x²" }, { K_EXP, "e^x" }, { K_COMMA, "," },
        { K_SIN, "sin" }, { K_COS, "cos" }, { K_TAN, "tan" }, { K_LPAR, "(" },
        { K_RPAR, ")" }, { K_7, "7" }, { K_8, "8" }, { K_9, "9" }, { K_DEL, "DEL" },
        { K_4, "4" }, { K_5, "5" }, { K_6, "6" }, { K_MUL, "×" }, { K_DIV, "÷" },
        { K_1, "1" }, { K_2, "2" }, { K_3, "3" }, { K_PLUS, "+" }, { K_MINUS, "−" },
        { K_0, "0" }, { K_DOT, "." }, { K_EXP10, "×10^x" }, { K_FORMAT, "FORMAT" },
        { K_EXE, "EXE" }, { K_AC, "AC" },
    };
    for(unsigned i = 0; i < sizeof names / sizeof *names; i++)
        if(names[i].code == code)
            return names[i].name;
    return "?";
}
