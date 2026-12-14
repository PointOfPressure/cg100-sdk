/* Simulator test: every gint drawing call the sim has, to compare with gint. */
#include "cg.h"
int main(void)
{
    if(!cg_init()) return 1;
    ui_frame("Shapes");
    dcircle(40, 70, 25, C_RGB(31, 20, 0), CG_FG);
    dcircle(110, 70, 18, C_NONE, C_RED);
    dcircle(160, 70, 1, C_BLUE, C_BLUE);
    dellipse(190, 45, 280, 95, C_GREEN, CG_FG);
    dellipse(290, 50, 300, 90, C_NONE, C_BLUE);
    dellipse(310, 60, 390, 61, C_NONE, C_BLUE);
    drect_border(10, 110, 120, 160, C_LIGHT, 3, C_DARK);
    int xs[] = { 150, 220, 200, 130 }, ys[] = { 110, 120, 170, 150 };
    dpoly(xs, ys, 4, C_RGB(10, 20, 31), CG_FG);
    drect(240, 110, 300, 170, C_INVERT);
    dline(310, 110, 390, 170, CG_FG);
    dline(390, 110, 310, 170, C_RED);
    dline(320, 175, 330, 110, C_BLUE);
    font_t const *old = dfont(&font_m);
    dtext_opt(200, 190, C_WHITE, C_BLUE, DTEXT_CENTER, DTEXT_MIDDLE, "Centre ≈ π", -1);
    dprint_opt(390, 200, CG_FG, C_NONE, DTEXT_RIGHT, DTEXT_BOTTOM, "%d + %.2f", 7, 3.14159);
    dfont(old);
    dupdate();
    key_wait();
    cg_quit();
    return 0;
}
