/* Settings: a main menu, a scrolling list of options, and the options kept
   in a file between runs.

   Shows: ui_menu(), a list you draw yourself (cursor, scrolling, values you
   change with LEFT/RIGHT), key_wait() for screens that only change on a
   key, save_read()/save_write() for settings.
   Keys: UP/DOWN pick, LEFT/RIGHT change, EXE toggles, BACK goes back. */

#include "cg.h"
#include <stdio.h>
#include <string.h>

/* Everything that is saved. Bump VERSION when the layout changes, so an old
   file is ignored instead of read wrongly. */
#define VERSION 1
typedef struct {
    int version;
    int sound;          /* 0 off, 1 on */
    int speed;          /* 1 to 10 */
    int colour;         /* index into colour_names */
    int level;          /* 1 to 20 */
    int difficulty;     /* index into difficulty_names */
    int grid, hints, vibrate, autosave, dark_bar, big_text;     /* on/off */
} settings_t;

static settings_t settings;

static char const *const colour_names[] = { "Orange", "Blue", "Green", "Grey" };
static int const colour_values[] = { C_RGB(31, 14, 2), C_RGB(4, 12, 28), C_RGB(4, 22, 8), C_RGB(14, 14, 14) };
static char const *const difficulty_names[] = { "Easy", "Normal", "Hard" };

static void defaults(void)
{
    memset(&settings, 0, sizeof settings);
    settings.version = VERSION;
    settings.sound = 1;
    settings.speed = 5;
    settings.level = 1;
    settings.difficulty = 1;
    settings.hints = 1;
    settings.autosave = 1;
}

#define FILE_NAME "SETTINGS.CFG"

static void load(void)
{
    if(save_read(FILE_NAME, &settings, sizeof settings) != sizeof settings
       || settings.version != VERSION)
        defaults();
}

//--- The list of options ------------------------------------------------------

/* One row: its label, the setting it changes, and what kind of value it is */
enum { ONOFF, NUMBER, CHOICE };
typedef struct {
    char const *label;
    int *value;
    int kind;
    int min, max;                   /* NUMBER */
    char const *const *names;       /* CHOICE */
    int count;                      /* CHOICE */
} option_t;

static option_t const options[] = {
    { "Sound",        &settings.sound,      ONOFF,  0, 0, NULL, 0 },
    { "Speed",        &settings.speed,      NUMBER, 1, 10, NULL, 0 },
    { "Colour",       &settings.colour,     CHOICE, 0, 0, colour_names, 4 },
    { "Start level",  &settings.level,      NUMBER, 1, 20, NULL, 0 },
    { "Difficulty",   &settings.difficulty, CHOICE, 0, 0, difficulty_names, 3 },
    { "Grid",         &settings.grid,       ONOFF,  0, 0, NULL, 0 },
    { "Hints",        &settings.hints,      ONOFF,  0, 0, NULL, 0 },
    { "Vibrate",      &settings.vibrate,    ONOFF,  0, 0, NULL, 0 },
    { "Save on exit", &settings.autosave,   ONOFF,  0, 0, NULL, 0 },
    { "Dark title",   &settings.dark_bar,   ONOFF,  0, 0, NULL, 0 },
    { "Big text",     &settings.big_text,   ONOFF,  0, 0, NULL, 0 },
};
#define OPTIONS ((int)(sizeof options / sizeof *options))

/* Step a value by +1 or -1, wrapping round at the ends */
static void change(option_t const *o, int by)
{
    int v = *o->value + by;
    int lo = o->kind == NUMBER ? o->min : 0;
    int hi = o->kind == NUMBER ? o->max : o->kind == CHOICE ? o->count - 1 : 1;
    if(v > hi) v = lo;
    if(v < lo) v = hi;
    *o->value = v;
}

static char const *value_text(option_t const *o, char *buf, int size)
{
    if(o->kind == ONOFF)
        return *o->value ? "On" : "Off";
    if(o->kind == CHOICE)
        return o->names[*o->value];
    snprintf(buf, size, "%d", *o->value);
    return buf;
}

#define ROW_H   22
#define ROWS    8           /* rows that fit between the title and the hint */
#define LIST_Y  30

static void settings_page(void)
{
    settings_t before = settings;
    int cur = 0, scroll = 0;

    while(1) {
        /* keep the cursor on screen */
        if(cur < scroll) scroll = cur;
        if(cur >= scroll + ROWS) scroll = cur - ROWS + 1;

        ui_frame("Settings");
        for(int i = 0; i < ROWS && scroll + i < OPTIONS; i++) {
            int k = scroll + i, y = LIST_Y + i * ROW_H;
            option_t const *o = &options[k];
            bool sel = (k == cur);
            int fg = sel ? C_WHITE : CG_FG;
            char buf[16];
            if(sel)
                drect(0, y, DWIDTH - 9, y + ROW_H - 1, CG_ACCENT);
            text(12, y + 3, fg, &font_m, "%s", o->label);
            if(sel && o->kind != ONOFF)
                text_right(DWIDTH - 20, y + 3, fg, &font_m, "← %s →", value_text(o, buf, sizeof buf));
            else
                text_right(DWIDTH - 20, y + 3, fg, &font_m, "%s", value_text(o, buf, sizeof buf));
        }
        /* scroll bar: where the visible rows are in the whole list */
        int bar_h = ROWS * ROW_H;
        drect(DWIDTH - 6, LIST_Y, DWIDTH - 3, LIST_Y + bar_h - 1, C_RGB(26, 26, 26));
        int top = LIST_Y + bar_h * scroll / OPTIONS, len = bar_h * ROWS / OPTIONS;
        drect(DWIDTH - 6, top, DWIDTH - 3, top + len - 1, CG_DIM);
        ui_hint("←→: change     EXE: on/off     BACK: done");
        dupdate();

        /* Nothing moves on this screen, so wait for a key instead of looping */
        int k = key_wait();
        option_t const *o = &options[cur];
        if(k == K_UP)    cur = (cur + OPTIONS - 1) % OPTIONS;
        if(k == K_DOWN)  cur = (cur + 1) % OPTIONS;
        if(k == K_LEFT)  change(o, -1);
        if(k == K_RIGHT) change(o, +1);
        if((k == K_EXE || k == K_OK) && o->kind == ONOFF) change(o, +1);
        if(k == K_BACK)
            break;
    }

    /* Write the file only if something changed */
    if(memcmp(&before, &settings, sizeof settings)) {
        if(save_write(FILE_NAME, &settings, sizeof settings) < 0)
            ui_message("Settings", "Could not save the settings.");
    }
}

//--- Other pages --------------------------------------------------------------

static void show_page(void)
{
    char buf[16];
    ui_frame("Your settings");
    drect(12, 40, 60, 88, colour_values[settings.colour]);
    int y = 38;
    for(int i = 0; i < OPTIONS; i++) {
        option_t const *o = &options[i];
        int x = i < 6 ? 76 : 236, yy = y + (i % 6) * 22;
        text(x, yy, CG_DIM, &font_s, "%s", o->label);
        text(x + 86, yy, CG_FG, &font_s, "%s", value_text(o, buf, sizeof buf));
    }
    ui_hint("Any key: back");
    dupdate();
    key_wait();
}

int main(void)
{
    if(!cg_init())
        return 1;
    load();

    static char const *const items[] = { "Settings", "Show settings", "Reset to defaults", "About" };
    int pick = 0;
    while(1) {
        pick = ui_menu("Settings demo", items, 4, pick);
        if(pick < 0)
            break;                  /* BACK on the main menu: quit */
        if(pick == 0)
            settings_page();
        if(pick == 1)
            show_page();
        if(pick == 2 && ui_confirm("Reset", "Put every setting back to its default?")) {
            defaults();
            save_write(FILE_NAME, &settings, sizeof settings);
        }
        if(pick == 3)
            ui_message("About", "A menu and a list of settings, kept in SETTINGS.CFG. "
                       "An example from the CG100 SDK.");
    }

    cg_quit();
    return 0;
}
