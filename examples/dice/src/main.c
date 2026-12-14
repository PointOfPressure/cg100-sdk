/* Dice: roll 1 to 6 dice with 4 to 20 sides.
   Written from llms-full.txt alone, as a test of that file.
   Keys: EXE rolls, UP/DOWN more or fewer dice, LEFT/RIGHT sides, BACK quits. */
#include "cg.h"
#include <stdio.h>
#include <string.h>

static int const sides_list[] = { 4, 6, 8, 10, 12, 20 };
static int count = 2, sides_i = 1;
static int values[6];
static int total, rolls;

static uint32_t seed = 12345;
static int rnd(int n)
{
    seed = seed * 1103515245 + 12345;
    return (int)((seed >> 16) % n);
}

/* pips of a six-sided die face */
static void pips(int x, int y, int size, int v)
{
    int c = size / 2, q = size / 4, r = size / 10;
    int px[9] = { q, c, size - q, q, c, size - q, q, c, size - q };
    int py[9] = { q, q, q, c, c, c, size - q, size - q, size - q };
    static char const *const map[7] = { "", "....x....", "x.......x", "x...x...x",
                                       "x.x...x.x", "x.x.x.x.x", "x.xx.xx.x" };
    for(int i = 0; i < 9; i++)
        if(map[v][i] == 'x')
            dcircle(x + px[i], y + py[i], r, CG_FG, CG_FG);
}

static void draw(bool rolling)
{
    ui_frame("Dice");
    text_right(DWIDTH - 8, 6, C_WHITE, &font_s, "%dd%d", count, sides_list[sides_i]);
    int size = 52, gap = 10;
    int w = count * size + (count - 1) * gap;
    int x0 = (DWIDTH - w) / 2, y0 = 50;
    for(int i = 0; i < count; i++) {
        int x = x0 + i * (size + gap);
        drect_border(x, y0, x + size - 1, y0 + size - 1, C_WHITE, 2, CG_FG);
        if(values[i] == 0)
            continue;
        if(sides_list[sides_i] == 6)
            pips(x, y0, size, values[i]);
        else
            text_center(x + size / 2, y0 + 15, CG_FG, &font_l, "%d", values[i]);
    }
    if(rolls > 0 && !rolling)
        text_center(DWIDTH / 2, 130, CG_FG, &font_l, "Total: %d", total);
    text_center(DWIDTH / 2, 170, CG_DIM, &font_s, "Rolls so far: %d", rolls);
    ui_hint("EXE: roll   ↑↓: dice   ←→: sides   BACK: quit");
    dupdate();
}

static void roll(void)
{
    seed ^= cg_ms();
    /* a short shake: random faces for half a second */
    for(int f = 0; f < 8; f++) {
        for(int i = 0; i < count; i++)
            values[i] = 1 + rnd(sides_list[sides_i]);
        draw(true);
        cg_sleep_ms(60);
    }
    total = 0;
    for(int i = 0; i < count; i++) {
        values[i] = 1 + rnd(sides_list[sides_i]);
        total += values[i];
    }
    rolls++;
}

int main(void)
{
    if(!cg_init())
        return 1;
    if(save_read("DICE.SAV", &rolls, sizeof rolls) != sizeof rolls)
        rolls = 0;
    int start_rolls = rolls;

    while(1) {
        draw(false);
        int k = key_wait();
        if(k == K_BACK)
            break;
        if(k == K_EXE || k == K_OK)
            roll();
        if(k == K_UP && count < 6) { count++; memset(values, 0, sizeof values); }
        if(k == K_DOWN && count > 1) { count--; memset(values, 0, sizeof values); }
        if(k == K_RIGHT) { sides_i = (sides_i + 1) % 6; memset(values, 0, sizeof values); }
        if(k == K_LEFT) { sides_i = (sides_i + 5) % 6; memset(values, 0, sizeof values); }
    }
    if(rolls != start_rolls)
        save_write("DICE.SAV", &rolls, sizeof rolls);

    cg_quit();
    return 0;
}
