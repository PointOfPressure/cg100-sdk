/* Plot: graphs of a few functions, with panning and zooming.

   Shows: maths with <math.h> (double works, in software: no FPU), mapping
   between graph and screen coordinates, lines with dline(), numbers with
   "%g", redrawing only when a key changes something (key_wait).
   Keys: EXE next function, arrows move, + and - zoom, 0 resets, BACK quits. */

#include "cg.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

/* The functions. Each has a name to show (maths symbols are in the fonts). */
static double f_sin(double x)   { return sin(x); }
static double f_par(double x)   { return x * x - 2; }
static double f_cub(double x)   { return x * x * x - 3 * x; }
static double f_inv(double x)   { return 1 / x; }
static double f_sqrt(double x)  { return sqrt(x); }
static double f_exp(double x)   { return exp(x) / 4; }
static double f_damp(double x)  { return 3 * cos(2 * x) * exp(-x * x / 8); }

static struct { char const *name; double (*f)(double); } const funcs[] = {
    { "y = sin x",          f_sin },
    { "y = x² − 2",         f_par },
    { "y = x³ − 3x",        f_cub },
    { "y = 1/x",            f_inv },
    { "y = √x",             f_sqrt },
    { "y = e^x / 4",         f_exp },
    { "y = 3cos(2x)·e^(−x²/8)", f_damp },
};
#define FUNCS ((int)(sizeof funcs / sizeof *funcs))

/* The graph area: under the title bar, above the hint line */
#define GX0 0
#define GY0 26
#define GX1 (DWIDTH - 1)
#define GY1 (DHEIGHT - 19)

/* The view: centre and how many units the width covers */
static double cx, cy, span;

static void reset_view(void)
{
    cx = 0;
    cy = 0;
    span = 16;
}

static double units_per_px(void) { return span / (GX1 - GX0); }
static int sx(double x) { return GX0 + (int)lround((x - cx) / units_per_px() + (GX1 - GX0) / 2.0); }
static int sy(double y) { return GY0 + (int)lround((GY1 - GY0) / 2.0 - (y - cy) / units_per_px()); }
static double gx(int px) { return cx + (px - GX0 - (GX1 - GX0) / 2.0) * units_per_px(); }

/* A step for the grid: 1, 2 or 5 times a power of ten, about 40 px apart */
static double grid_step(void)
{
    double raw = units_per_px() * 40, p = pow(10, floor(log10(raw)));
    if(raw / p < 2) return p;
    if(raw / p < 5) return 2 * p;
    return 5 * p;
}

static void draw(int which)
{
    ui_frame(funcs[which].name);
    drect(GX0, GY0, GX1, GY1, CG_BG);

    /* grid lines and the numbers on them */
    double step = grid_step();
    double x0 = gx(GX0), x1 = gx(GX1);
    double y0 = cy - (GY1 - GY0) / 2.0 * units_per_px(), y1 = cy + (GY1 - GY0) / 2.0 * units_per_px();
    int ax = sx(0), ay = sy(0);
    for(double v = ceil(x0 / step) * step; v <= x1; v += step) {
        int px = sx(v);
        dline(px, GY0, px, GY1, C_RGB(28, 28, 28));
        if(fabs(v) > step / 2 && px > GX0 + 12 && px < GX1 - 12) {
            int ty = (ay < GY0 + 2 || ay > GY1 - 14) ? GY1 - 13 : ay + 2;
            text_center(px, ty, CG_DIM, &font_s, "%g", v);
        }
    }
    for(double v = ceil(y0 / step) * step; v <= y1; v += step) {
        int py = sy(v);
        dline(GX0, py, GX1, py, C_RGB(28, 28, 28));
        if(fabs(v) > step / 2 && py > GY0 + 8 && py < GY1 - 8) {
            int tx = (ax < GX0 + 2 || ax > GX1 - 30) ? GX0 + 3 : ax + 3;
            text(tx, py - 6, CG_DIM, &font_s, "%g", v);
        }
    }
    /* the axes, if they are on screen */
    if(ay >= GY0 && ay <= GY1) dline(GX0, ay, GX1, ay, CG_FG);
    if(ax >= GX0 && ax <= GX1) dline(ax, GY0, ax, GY1, CG_FG);

    /* the curve: one point per pixel column, joined by lines */
    int last_y = 0;
    bool have_last = false;
    for(int px = GX0; px <= GX1; px++) {
        double y = funcs[which].f(gx(px));
        if(!isfinite(y) || fabs(y - cy) > 1e6) { have_last = false; continue; }
        int py = sy(y);
        /* don't join across a jump bigger than the screen (1/x at 0) */
        if(have_last && abs(py - last_y) < (GY1 - GY0))
            dline(px - 1, last_y, px, py, CG_ACCENT);
        last_y = py;
        have_last = true;
    }
    /* keep the curve inside the graph area */
    drect(0, GY1 + 1, DWIDTH - 1, DHEIGHT - 1, CG_BG);
    drect(0, 0, DWIDTH - 1, GY0 - 1, CG_BAR);
    text(8, 4, C_WHITE, &font_m, "%s", funcs[which].name);
    text_right(DWIDTH - 8, 6, C_WHITE, &font_s, "%d/%d   x: %g to %g", which + 1, FUNCS, x0, x1);
    ui_hint("EXE: next   arrows: move   + −: zoom   0: reset   BACK: quit");
    dupdate();
}

int main(void)
{
    if(!cg_init())
        return 1;

    int which = 0;
    reset_view();
    while(1) {
        draw(which);
        int k = key_wait();     /* nothing moves until a key: just wait */
        double move = span / 8;
        if(k == K_BACK) break;
        if(k == K_EXE || k == K_OK) { which = (which + 1) % FUNCS; reset_view(); }
        if(k == K_LEFT)  cx -= move;
        if(k == K_RIGHT) cx += move;
        if(k == K_UP)    cy += move;
        if(k == K_DOWN)  cy -= move;
        if(k == K_PLUS  && span > 0.01) span /= 2;
        if(k == K_MINUS && span < 1e5)  span *= 2;
        if(k == K_0) reset_view();
    }

    cg_quit();
    return 0;
}
