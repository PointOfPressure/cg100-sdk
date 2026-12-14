/* cg.h: the shared base for Sayer's fx-CG100 add-ins.

   Start:   if(!cg_init()) return 1;
   Loop:    keys_update(); ...draw...; dupdate(); cg_sleep_ms(16);
   Finish:  cg_quit(); return 0;

   Drawing is gint's (gint/display.h): dclear, drect, dline, dpixel, dimage,
   dupdate. The screen is 396 x 224 (DWIDTH x DHEIGHT), colours are RGB565:
   C_RGB(r, g, b) with each part 0-31. Rules and background: ../README.md. */
#ifndef CG_H
#define CG_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <gint/display.h>
#include "clock.h"     /* CLK1: the power modes (Battery Saver / Normal / Fast) */

//--- System ------------------------------------------------------------------

/* Checks the calculator and OS, protects the add-in's code pages against the
   OS (needed for files), starts the millisecond clock, waits for the launch
   key to be released. If it returns false, return from main() at once.
   Hold DEL while launching for a safe start (no page pinning). */
bool cg_init(void);   /* false at once in CASIO's Exam Mode (exam.h) */
/* BOOT1: the loader started this add-in at power-on (its info list, tag 0x20) */
bool cg_power_on_start(void);
/* Set true before cg_init() to list each start-up step on screen: if the
   add-in dies while starting, the last line names the step. */
extern bool cg_trace;
/* Waits for all keys to be released and stops the clock. Call before
   returning from main(). */
void cg_quit(void);
/* Milliseconds since cg_init() (one step per tick: 4 ms unless cg_tick_ms()
   changed it; pauses during file access). GINT1: on the CG100+ gint
   (GINT_CU) it is real time from a free-running 32768 Hz timer, file access
   and the OS's power-off included. */
uint32_t cg_ms(void);
void cg_sleep_ms(int ms);
/* BAT1: the clock's tick, in ms (4 by default: 250 wake-ups a second). Every
   tick wakes the CPU, so an add-in that waits for keys most of the time can
   slow it: CG100+ uses 16. 0 = back to 4. */
void cg_tick_ms(int ms);
/* BAT1: sleep until the clock's next tick (the CPU sleeps in between).
   key_wait() and key_wait_timeout() wait this way, one key scan per tick.
   It also looks after the remote link (closed while no cable is in). */
void cg_idle(void);
/* GINT1: sleep for up to ms (ms < 0: no deadline of the caller's own). On the
   CG100+ gint (GINT_CU, toolchain-gint1) nothing ticks while nobody presses a
   key: one timer for the deadline, and the key scanner's interrupt wakes it
   on a key (once that interrupt has been seen to work; until then, and while
   a key is held, it wakes every tick as cg_idle() does). On any other gint it
   is cg_idle(). key_wait() and key_wait_timeout() wait this way. */
void cg_idle_for(int ms);
/* BAT1: send only this box of the VRAM to the display (corners included),
   e.g. a blinking cursor, instead of the whole frame with dupdate(). */
void cg_update_rect(int x0, int y0, int x1, int y1);
/* "02.20.0000" */
char const *cg_os_version(void);
/* Free heap in bytes (malloc can give about this much in total). */
size_t cg_ram_free(void);
/* Size of the add-in's code + data image in bytes. */
uint32_t cg_image_size(void);
/* Emergency exit: hold SHIFT + 7 + 3 + AC for 2 s and the add-in quits, even
   from an endless loop. On by default. */
void cg_kill_chord(bool enabled);

//--- Remote link --------------------------------------------------------------

/* With the calculator on USB, `cg100-remote` on the laptop takes screenshots
   and presses keys in the running add-in. cg_init() opens the link unless
   cg_remote is set to false first; cg_quit() closes it. Key presses arrive
   through keys_update() / key_wait() like real ones.
   BAT1: the USB module draws current while open, so the link only stays open
   while a cable is in (VBUS). With none, cg_idle() closes it and looks for a
   cable again every 10 s (it opens it for 10 ms to read VBUS); a cable with
   no host on it is let go after 30 s and looked at again a minute later. */
extern bool cg_remote;
bool cg_remote_start(void);
/* One block of cg100-remote's LZ format; returns the unpacked size or -1 */
int cg_lz_unpack(uint8_t const *s, int slen, uint8_t *dst, int dmax);
void cg_remote_stop(void);
bool cg_remote_connected(void);
/* CLK1: the USB module is powered (link open, host or not): never a raised clock */
bool cg_remote_open(void);

//--- Keys ---------------------------------------------------------------------

/* Codes are (row << 4) | (7 - column), read straight from the keyboard chip.
   gint's own key names are wrong for part of this keyboard: never use
   getkey() or keydown(). */
enum {
    K_ON = 0x91, K_HOME = 0x92, K_PREVTAB = 0x93, K_UP = 0x94, K_NEXTTAB = 0x95, K_PGUP = 0x96,
    K_SETTINGS = 0x81, K_BACK = 0x82, K_LEFT = 0x83, K_OK = 0x84, K_RIGHT = 0x85, K_PGDOWN = 0x86,
    K_SHIFT = 0x71, K_ALPHA = 0x72, K_VARIABLE = 0x73, K_DOWN = 0x74, K_CATALOG = 0x75, K_TOOLS = 0x76,
    K_XTT = 0x61, K_FRAC = 0x62, K_SQRT = 0x63, K_POW = 0x64, K_SQUARE = 0x65, K_EXP = 0x66,
    K_COMMA = 0x51, K_SIN = 0x52, K_COS = 0x53, K_TAN = 0x54, K_LPAR = 0x55, K_RPAR = 0x56,
    K_7 = 0x41, K_8 = 0x42, K_9 = 0x43, K_DEL = 0x44,
    K_4 = 0x31, K_5 = 0x32, K_6 = 0x33, K_MUL = 0x34, K_DIV = 0x35,
    K_1 = 0x21, K_2 = 0x22, K_3 = 0x23, K_PLUS = 0x24, K_MINUS = 0x25,
    K_0 = 0x11, K_DOT = 0x12, K_EXP10 = 0x13, K_FORMAT = 0x14, K_EXE = 0x15,
    K_AC = 0x07,
};

/* Read the keyboard. Call once per frame; the functions below answer from
   this reading. */
void keys_update(void);
bool key_down(int code);       /* held now */
bool key_pressed(int code);    /* went down since the last keys_update() */
bool key_released(int code);   /* went up since the last keys_update() */
/* Casio's auto-repeat, as OS 02.20 does it (EZ2, read from the OS's key
   interrupt handler at 0x8029AD5C; REPORT-ez2.md):
   - only the four cursor keys repeat (the handler checks for exactly those
     matrix places; the mode in which any key repeats, 0x8029B138, is never
     switched on). DEL, digits, EXE, OK and the menu keys give one press;
   - the first repeat comes 20 key-scan ticks after the press, then one every
     2 ticks while the OS waits for a key (every key wait sets this with
     0x8029B3B4(20, 2) through 0x8025F8FC). A tick is KEYSC's interval,
     KIUINTERVALREG = 200 (0x8029AB6A): 25 ms, Casio's key tick since the
     fx-9860 (Bkey_Set_RepeatTime counts in it), so 500 ms, then 50 ms
     (20 a second). The emulator cannot hold a key: the tick length is the
     one number still to be timed on the device (DEVICE-TODO.md).
   A gap of more than KEY_STALL_MS between two scans (the program was busy)
   restarts the wait (KEY_REPEAT_NEXT_MS once repeating), so a held key never
   fires a burst after a slow step (INP1). The repeats keep to their 50 ms
   on average whatever the scan tick (16 ms in CG100+: 48 or 64 ms apart). */
#define KEY_REPEAT_FIRST_MS 500
#define KEY_REPEAT_NEXT_MS  50
#define KEY_STALL_MS        100
bool key_repeats(int code);
/* KEYS1: set by the program: DEL repeats too (keys.c) */
extern bool key_del_repeats;
/* Like key_pressed(), and then again and again while the key stays held
   (only for the keys key_repeats() names). For cursors and lists. */
bool key_repeat(int code);
/* EZ2: when the last key key_wait() / key_wait_timeout() gave was a repeat,
   how long (ms) that key has been held since it went down; 0 for a fresh
   press. Graph&Table pans further the longer an arrow is held. */
int key_held_ms(void);
/* Code of a key that was just pressed, or -1. */
int key_any_pressed(void);
bool key_any_down(void);
/* Wait for the next key press (with repeat) and return its code. */
int key_wait(void);
/* The same, but gives up after ms milliseconds and returns -1 (for blinking). */
int key_wait_timeout(int ms);
/* Wait (at most 3 s) until every key is up. */
void key_wait_release(void);
/* "EXE", "sin", "7"... for a code; "?" if unknown. */
char const *key_name(int code);

//--- Text ---------------------------------------------------------------------

/* Four fonts with ASCII, Latin-1, Greek, arrows and maths symbols. Write the
   symbols straight into strings: "θ = π/3, √2 ≈ 1.414". */
extern font_t font_s;      /* small, 13 px lines */
extern font_t font_m;      /* normal, 17 px lines */
extern font_t font_l;      /* large bold, 23 px lines */
extern font_t font_mono;   /* fixed width, 14 px lines */

/* printf-style text with its top-left corner at (x, y). Returns the x just
   after the text. */
int text(int x, int y, int color, font_t const *font, char const *fmt, ...);
/* Same, centred on x / ending at x. */
void text_center(int x, int y, int color, font_t const *font, char const *fmt, ...);
void text_right(int x, int y, int color, font_t const *font, char const *fmt, ...);
int text_width(font_t const *font, char const *str);
int text_height(font_t const *font);
/* Word-wrapped text in a column of the given width; "\n" starts a new line.
   Returns the y below the last line. */
int text_wrap(int x, int y, int width, int color, font_t const *font, char const *str);

//--- Screens ------------------------------------------------------------------

#define CG_BG      C_WHITE
#define CG_FG      C_BLACK
#define CG_BAR     C_RGB(3, 4, 6)       /* title bar */
#define CG_ACCENT  C_RGB(31, 14, 2)     /* selection */
#define CG_DIM     C_RGB(12, 12, 12)

/* Clears the screen and draws the title bar. Content starts at y = 30. */
void ui_frame(char const *title);
/* A line of help at the bottom of the screen. */
void ui_hint(char const *hint);
/* A list to pick from. Up/down move, OK or EXE picks, BACK leaves.
   Returns the index picked, or -1. start = item selected at first. */
int ui_menu(char const *title, char const *const *items, int count, int start);
/* A message; waits for OK, EXE or BACK. */
void ui_message(char const *title, char const *text);
/* A question; OK or EXE = true, BACK = false. */
bool ui_confirm(char const *title, char const *text);

//--- Files --------------------------------------------------------------------

/* Files live in the root of the calculator's storage. Names are 8.3 ("SCORES.DAT").
   Each call hands control to the OS for a moment (tens of ms; writes can take
   longer): never call these every frame. Negative results are errors:
   -1 = no such file, -100.. = this library refused (bad name, no memory). */

/* Reads up to max bytes; returns the number read. */
int file_read(char const *name, void *buf, int max);
/* Reads up to size bytes starting at offset (for streaming a big file);
   returns the number read, 0 at or past the end. */
int file_read_part(char const *name, int offset, void *buf, int size);
/* Storage files matching a pattern ("*.g3a"), in the OS's order, as MPM
   lists add-ins. Returns how many were written to out, or an error.
   MPM's filter: files under 0x7002 bytes (28,674) are left out, so this
   doesn't find small data files: try their names with file_size(). */
typedef struct { char name[16]; uint32_t size; } file_entry_t;
int file_list(char const *pattern, file_entry_t *out, int max);
/* Creates or replaces the file. Sizes are rounded up to an even number of
   bytes (an OS limit). Returns 0 or an error. */
int file_write(char const *name, void const *data, int size);
/* A big file in parts: offset 0 first (creates it with size total), then the
   rest in order; even part sizes except the last. Use for files over ~64 KB. */
int file_write_part(char const *name, int offset, void const *data, int size, int total);
/* Size in bytes, or an error. */
int file_size(char const *name);
int file_delete(char const *name);
/* KEYS1: a folder in the root (fine if it is there already); names may then be
   "FOLDER\\NAME.EXT" (one level) */
int file_mkdir(char const *name);
/* RIG1: true while the rig replays keys over the cable: writes and deletes do
   nothing and return 0 (lib/remote.c "sandbox"; a restart ends it) */
extern bool cg_files_sandbox;

/* Save data with a length and a checksum, so a damaged or foreign file is
   refused instead of loaded. save_read() returns the size, or an error
   (-110 = not a save file or damaged, -111 = larger than max). */
int save_write(char const *name, void const *data, int size);
int save_read(char const *name, void *buf, int max);

/* Numbers for a diagnostics screen. */
typedef struct {
    int pages;        /* code pages found */
    int pinned;       /* code pages the OS can no longer evict */
    int repairs;      /* pages put back after file access */
    int misses;       /* pages reloaded on demand */
    int os_calls;     /* file operations so far */
    bool safe_start;  /* DEL was held at launch */
} cg_protect_t;
cg_protect_t cg_protect_info(void);

//--- More headers (include them yourself when you need them) ------------------

/* battery.h  cg_battery_level(): 3, 2, 1 bars, 17 low, 18 dead, 0 unknown.
               An OS call: now and then, never every frame.
   power.h    cg_power_off(): switch off the OS's way; returns when ON is
               pressed (redraw then). Use it instead of gint_poweroff().
   clock.h    cg_clock_mode(): Battery Saver / Normal / Fast CPU clock.
               Normal (the default) never touches the clock.
   exam.h     why cg_init() says no in CASIO's Exam Mode. Optional: define
               char const cg_app_name[] = "Snake"; and the refusal names it. */

#endif /* CG_H */
