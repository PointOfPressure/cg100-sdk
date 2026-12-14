/* Timer: a stopwatch with laps, and a countdown timer.

   Shows: measuring time with cg_ms(), a screen that updates while it
   runs, two pages switched with LEFT/RIGHT, a flashing alarm.
   Keys: LEFT/RIGHT page, EXE start/stop, OK lap, DEL reset,
   UP/DOWN set the timer's minutes, BACK quits. */

#include "cg.h"
#include <stdio.h>

/* "mm:ss.cc" from milliseconds */
static void format_time(uint32_t ms, char *out, int size)
{
    uint32_t cs = ms / 10;
    snprintf(out, size, "%02u:%02u.%02u", (unsigned)(cs / 6000), (unsigned)(cs / 100 % 60), (unsigned)(cs % 100));
}

/* The two page names at the top, the current one highlighted */
static void draw_tabs(int page)
{
    static char const *const names[] = { "Stopwatch", "Timer" };
    ui_frame("Timer");
    for(int i = 0; i < 2; i++) {
        int x0 = 100 + i * 100, x1 = x0 + 96;
        if(i == page)
            drect(x0, 2, x1, 23, CG_ACCENT);
        text_center((x0 + x1) / 2, 5, C_WHITE, &font_m, "%s", names[i]);
    }
}

//--- Stopwatch -----------------------------------------------------------------

#define MAX_LAPS 5
static bool sw_running;
static uint32_t sw_start, sw_total;     /* total: time before the last start */
static uint32_t laps[MAX_LAPS];
static int lap_count;

static uint32_t sw_now(void)
{
    return sw_total + (sw_running ? cg_ms() - sw_start : 0);
}

static void stopwatch_key(int k)
{
    if(k == K_EXE) {
        if(sw_running) sw_total += cg_ms() - sw_start;
        else sw_start = cg_ms();
        sw_running = !sw_running;
    }
    if(k == K_OK && sw_running) {
        /* keep the newest MAX_LAPS laps */
        if(lap_count == MAX_LAPS) {
            for(int i = 1; i < MAX_LAPS; i++) laps[i - 1] = laps[i];
            lap_count--;
        }
        laps[lap_count++] = sw_now();
    }
    if(k == K_DEL && !sw_running) {
        sw_total = 0;
        lap_count = 0;
    }
}

static void stopwatch_draw(void)
{
    char t[16];
    format_time(sw_now(), t, sizeof t);
    text_center(DWIDTH / 2, 50, CG_FG, &font_l, "%s", t);
    for(int i = 0; i < lap_count; i++) {
        format_time(laps[i], t, sizeof t);
        text(130, 90 + i * 20, CG_DIM, &font_m, "Lap %d", i + 1);
        text_right(266, 92 + i * 20, CG_FG, &font_mono, "%s", t);   /* mono is 3 px shorter */
    }
    ui_hint(sw_running ? "EXE: stop     OK: lap" : "EXE: start     DEL: reset     ←→: page     BACK: quit");
}

//--- Countdown timer -------------------------------------------------------------

static int tm_minutes = 1;
static bool tm_running, tm_ringing;
static uint32_t tm_end, tm_left_ms = 60000;     /* left_ms: while paused */

static uint32_t tm_left(void)
{
    if(!tm_running) return tm_left_ms;
    int32_t left = (int32_t)(tm_end - cg_ms());
    return left > 0 ? (uint32_t)left : 0;
}

static void timer_key(int k)
{
    if(tm_ringing) {
        /* any key stops the alarm */
        tm_ringing = false;
        tm_left_ms = tm_minutes * 60000u;
        return;
    }
    if(!tm_running && (k == K_UP || k == K_DOWN)) {
        tm_minutes += (k == K_UP) ? 1 : -1;
        if(tm_minutes < 1) tm_minutes = 1;
        if(tm_minutes > 99) tm_minutes = 99;
        tm_left_ms = tm_minutes * 60000u;
    }
    if(k == K_EXE) {
        if(tm_running) tm_left_ms = tm_left();
        else tm_end = cg_ms() + tm_left_ms;
        tm_running = !tm_running;
    }
    if(k == K_DEL && !tm_running)
        tm_left_ms = tm_minutes * 60000u;
}

static void timer_draw(void)
{
    char t[16];
    if(tm_running && tm_left() == 0) {
        tm_running = false;
        tm_ringing = true;
    }
    if(tm_ringing) {
        /* flash: the colours swap twice a second */
        bool on = (cg_ms() / 250) % 2;
        drect(0, 26, DWIDTH - 1, DHEIGHT - 1, on ? CG_ACCENT : CG_BG);
        text_center(DWIDTH / 2, 90, on ? C_WHITE : CG_FG, &font_l, "Time's up");
        ui_hint("Any key: stop");
        return;
    }
    format_time(tm_left(), t, sizeof t);
    text_center(DWIDTH / 2, 50, CG_FG, &font_l, "%s", t);
    text_center(DWIDTH / 2, 100, CG_DIM, &font_m, "%d minute%s", tm_minutes, tm_minutes > 1 ? "s" : "");
    ui_hint(tm_running ? "EXE: pause" : "↑↓: minutes     EXE: start     DEL: reset     BACK: quit");
}

int main(void)
{
    if(!cg_init())
        return 1;

    int page = 0;
    while(1) {
        keys_update();
        int k = key_any_pressed();
        if(k == K_BACK && !tm_ringing)
            break;
        if(!tm_ringing && k == K_LEFT)  page = 0;
        if(!tm_ringing && k == K_RIGHT) page = 1;
        if(k >= 0) {
            if(page == 0) stopwatch_key(k);
            else timer_key(k);
        }
        /* the timer counts down on either page; ring on its page */
        if(tm_running && tm_left() == 0)
            page = 1;

        draw_tabs(page);
        if(page == 0) stopwatch_draw();
        else timer_draw();
        dupdate();
        cg_sleep_ms(20);    /* about 40 frames a second is plenty for a clock */
    }

    cg_quit();
    return 0;
}
