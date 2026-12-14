/* Notes: short text notes, typed with the calculator's keys and kept in
   files NOTE1.TXT ... NOTE9.TXT.

   Shows: turning keys into letters (ALPHA), a text cursor, a blinking
   cursor with key_wait_timeout(), file_read() / file_write() / file_delete().
   Keys in a note: ALPHA switches 123 -> ABC -> abc, DOT is a space in
   ABC/abc, EXE a new line, DEL deletes, arrows move, BACK saves and leaves. */

#include "cg.h"
#include <stdio.h>
#include <string.h>

#define MAX_TEXT 2000
#define COLS     55         /* font_mono is 7 px wide: 55 characters a line */
#define LINES    11
#define LINE_H   16
#define TEXT_X   6
#define TEXT_Y   32

//--- Keys to characters ---------------------------------------------------------

/* The letters printed above the keys, as CASIO's OS types them with ALPHA */
static int const letter_keys[26] = {
    K_XTT, K_FRAC, K_SQRT, K_POW, K_SQUARE, K_EXP, K_COMMA,        /* A-G */
    K_SIN, K_COS, K_TAN, K_LPAR, K_RPAR,                           /* H-L */
    K_7, K_8, K_9, K_4, K_5, K_6,                                  /* M-R */
    K_MUL, K_DIV, K_1, K_2, K_3, K_PLUS, K_MINUS, K_0,             /* S-Z */
};

enum { MODE_123, MODE_ABC, MODE_abc };

/* The character a key types in a mode, or 0 */
static char key_char(int key, int mode)
{
    if(mode != MODE_123) {
        if(key == K_DOT)
            return ' ';
        for(int i = 0; i < 26; i++)
            if(letter_keys[i] == key)
                return (char)((mode == MODE_ABC ? 'A' : 'a') + i);
        return 0;
    }
    static struct { int key; char c; } const digits[] = {
        { K_0, '0' }, { K_1, '1' }, { K_2, '2' }, { K_3, '3' }, { K_4, '4' },
        { K_5, '5' }, { K_6, '6' }, { K_7, '7' }, { K_8, '8' }, { K_9, '9' },
        { K_DOT, '.' }, { K_PLUS, '+' }, { K_MINUS, '-' }, { K_MUL, '*' },
        { K_DIV, '/' }, { K_LPAR, '(' }, { K_RPAR, ')' }, { K_COMMA, ',' }, { K_POW, '^' },
    };
    for(unsigned i = 0; i < sizeof digits / sizeof *digits; i++)
        if(digits[i].key == key)
            return digits[i].c;
    return 0;
}

//--- The text and where each character goes on screen --------------------------

static char text_buf[MAX_TEXT + 1];
static int text_len;

/* Row and column of position pos: lines wrap at COLS and at '\n' */
static void locate(int pos, int *row, int *col)
{
    int r = 0, c = 0;
    for(int i = 0; i < pos; i++) {
        if(text_buf[i] == '\n' || c == COLS - 1) { r++; c = 0; }
        else c++;
    }
    *row = r;
    *col = c;
}

/* The position on row that is closest to col (the end if there is no such row) */
static int position_at(int row, int col)
{
    int r = 0, c = 0, best = -1;
    for(int i = 0; i <= text_len; i++) {
        if(r == row && c <= col) best = i;
        if(r > row || i == text_len) break;
        if(text_buf[i] == '\n' || c == COLS - 1) { r++; c = 0; }
        else c++;
    }
    return best >= 0 ? best : text_len;
}

static void draw_editor(char const *title, int cursor, int scroll, int mode, bool cursor_on)
{
    static char const *const mode_names[] = { "123", "ABC", "abc" };
    ui_frame(title);
    text_right(DWIDTH - 8, 5, C_WHITE, &font_s, "%s   %d/%d", mode_names[mode], text_len, MAX_TEXT);

    int r = 0, c = 0;
    char ch[2] = { 0, 0 };
    for(int i = 0; i <= text_len; i++) {
        int y = TEXT_Y + (r - scroll) * LINE_H;
        bool visible = r >= scroll && r < scroll + LINES;
        if(i == cursor && visible && cursor_on)
            drect(TEXT_X + c * 7, y - 1, TEXT_X + c * 7 + 1, y + 13, CG_ACCENT);
        if(i == text_len)
            break;
        if(visible && text_buf[i] != '\n') {
            ch[0] = text_buf[i];
            text(TEXT_X + c * 7 + 1, y, CG_FG, &font_mono, "%s", ch);
        }
        if(text_buf[i] == '\n' || c == COLS - 1) { r++; c = 0; }
        else c++;
    }
    ui_hint("ALPHA: 123/ABC/abc   DOT: space   EXE: new line   BACK: save");
}

//--- Editing one note ---------------------------------------------------------------

static void edit(char const *file)
{
    /* Read the whole note once */
    int n = file_read(file, text_buf, MAX_TEXT);
    text_len = n > 0 ? n : 0;
    while(text_len > 0 && text_buf[text_len - 1] == 0)    /* the OS pads files to even sizes */
        text_len--;
    text_buf[text_len] = 0;

    int cursor = text_len, scroll = 0, mode = MODE_abc;
    bool changed = false, blink = true;

    while(1) {
        int row, col;
        locate(cursor, &row, &col);
        if(row < scroll) scroll = row;
        if(row >= scroll + LINES) scroll = row - LINES + 1;
        draw_editor(file, cursor, scroll, mode, blink);
        dupdate();

        /* Wait for a key, but wake every half second to blink the cursor */
        int k = key_wait_timeout(500);
        if(k < 0) { blink = !blink; continue; }
        blink = true;

        char c = key_char(k, mode);
        if(c && text_len < MAX_TEXT) {
            memmove(text_buf + cursor + 1, text_buf + cursor, text_len - cursor);
            text_buf[cursor++] = c;
            text_len++;
            changed = true;
        }
        else if(k == K_EXE && text_len < MAX_TEXT) {
            memmove(text_buf + cursor + 1, text_buf + cursor, text_len - cursor);
            text_buf[cursor++] = '\n';
            text_len++;
            changed = true;
        }
        else if(k == K_DEL && cursor > 0) {
            memmove(text_buf + cursor - 1, text_buf + cursor, text_len - cursor);
            cursor--;
            text_len--;
            changed = true;
        }
        else if(k == K_ALPHA) mode = (mode + 1) % 3;
        else if(k == K_LEFT && cursor > 0) cursor--;
        else if(k == K_RIGHT && cursor < text_len) cursor++;
        else if(k == K_UP && row > 0) cursor = position_at(row - 1, col);
        else if(k == K_DOWN) cursor = position_at(row + 1, col);
        else if(k == K_BACK) break;
        text_buf[text_len] = 0;
    }

    /* Save once, when leaving, and only if something changed */
    if(changed) {
        int rc = text_len ? file_write(file, text_buf, text_len) : file_delete(file);
        if(rc < 0 && text_len)
            ui_message("Notes", "Could not save the note.");
    }
}

//--- The list of notes --------------------------------------------------------------

int main(void)
{
    if(!cg_init())
        return 1;

    static char names[9][16], labels[9][64];
    static char const *items[10];
    int pick = 0;

    while(1) {
        /* Which notes exist: try each name once, each time the list is shown.
           (file_list() can't do this: it skips files under 28 KB.) */
        int count = 0;
        items[0] = "New note";
        for(int n = 1; n <= 9; n++) {
            char name[16], first[25];
            snprintf(name, sizeof name, "NOTE%d.TXT", n);
            int got = file_read(name, first, sizeof first - 1);
            if(got < 0)
                continue;               /* no such note */
            first[got] = 0;
            char *nl = strchr(first, '\n');
            if(nl) *nl = 0;             /* the first line is the note's title */
            strcpy(names[count], name);
            snprintf(labels[count], sizeof labels[count], "%-10s %s", name, first);
            items[count + 1] = labels[count];
            count++;
        }

        pick = ui_menu("Notes", items, count + 1, pick);
        if(pick < 0)
            break;
        if(pick > 0) {
            edit(names[pick - 1]);
            continue;
        }
        /* New note: the first free NOTEn.TXT */
        char name[16] = "";
        for(int n = 1; n <= 9 && !name[0]; n++) {
            snprintf(name, sizeof name, "NOTE%d.TXT", n);
            for(int i = 0; i < count; i++)
                if(!strcmp(names[i], name)) name[0] = 0;
        }
        if(!name[0])
            ui_message("Notes", "There are 9 notes already. Delete one first: open it, clear it, BACK.");
        else
            edit(name);
    }

    cg_quit();
    return 0;
}
