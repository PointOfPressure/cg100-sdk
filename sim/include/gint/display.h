/* Host stand-in for gint/display.h (CG100 SDK simulator, sim/sim.c).

   The parts of gint's drawing API that add-ins on this SDK use, with gint's
   names, signatures and colours, drawn into a 396 x 224 RGB565 VRAM as on
   the calculator. Anything not here is not in the simulator: use it and the
   sim build stops with a link error naming it. Written for the SDK; the
   declarations follow gint (Lephenixnoir, git.planet-casio.com/Lephenixnoir/gint). */
#ifndef GINT_DISPLAY
#define GINT_DISPLAY

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

typedef unsigned int uint;
typedef uint16_t color_t;

#define DWIDTH  396
#define DHEIGHT 224
#define C_RGB(r,g,b) (((r) << 11) | ((g) << 6) | (b))

enum {
    C_WHITE = 0xffff, C_LIGHT = 0xad55, C_DARK = 0x528a, C_BLACK = 0x0000,
    C_RED = 0xf800, C_GREEN = 0x07e0, C_BLUE = 0x001f,
    C_NONE = -1, C_INVERT = -2,
};

extern uint16_t *gint_vram;

struct dwindow { int left, top, right, bottom; };
extern struct dwindow dwindow;
struct dwindow dwindow_set(struct dwindow new_mode);

void dupdate(void);
void dclear(color_t color);
void drect(int x1, int y1, int x2, int y2, int color);
void drect_border(int x1, int y1, int x2, int y2, int fill_color, int border_width, int border_color);
void dpixel(int x, int y, int color);
int dgetpixel(int x, int y);
void dline(int x1, int y1, int x2, int y2, int color);
void dhline(int y, int color);
void dvline(int x, int color);
void dcircle(int xm, int ym, int r, int fill_color, int border_color);
void dellipse(int x1, int y1, int x2, int y2, int fill_color, int border_color);
void dpoly(int const *x, int const *y, int N, int fill_color, int border_color);

/* Fonts: the SDK's four (lib/fonts) are made into this form by sim/mkhost.py */
typedef struct {
    char const *name;
    uint prop :1;
    uint8_t line_height;
    uint8_t data_height;
    uint8_t char_spacing;
    uint8_t line_distance;
    uint16_t width;                 /* widest glyph */
    /* simulator only */
    int sim_count;
    uint32_t const *sim_codes;      /* sorted code points */
    uint8_t const *sim_widths;
    uint32_t const *sim_offsets;    /* bit offset of each glyph in sim_bits */
    uint8_t const *sim_bits;        /* rows of width bits, MSB first, packed */
} font_t;

font_t const *dfont(font_t const *font);
font_t const *dfont_default(void);
void dsize(char const *str, font_t const *font, int *w, int *h);
void dnsize(char const *str, int size, font_t const *font, int *w, int *h);
char const *drsize(char const *str, font_t const *font, int width, int *w);

enum { DTEXT_LEFT = 0, DTEXT_CENTER = 1, DTEXT_RIGHT = 2,
       DTEXT_TOP = 0, DTEXT_MIDDLE = 1, DTEXT_BOTTOM = 2 };

void dtext_opt(int x, int y, int fg, int bg, int halign, int valign, char const *str, int size);
#define dtext_opt8(x,y,fg,bg,h,v,str,sz,...) dtext_opt(x,y,fg,bg,h,v,str,sz)
#define dtext_opt(...) dtext_opt8(__VA_ARGS__, -1)
void dtext(int x, int y, int fg, char const *str);
void dprint_opt(int x, int y, int fg, int bg, int halign, int valign, char const *format, ...)
    __attribute__((format(printf, 7, 8)));
void dprint(int x, int y, int fg, char const *format, ...) __attribute__((format(printf, 4, 5)));

/* Images: PNGs in the add-in's assets/, made into this form by sim/mkhost.py.
   On the calculator fxconv makes them; draw them the same way. */
enum {
    IMAGE_RGB565 = 0, IMAGE_RGB565A = 1, IMAGE_P8_RGB565 = 4,
    IMAGE_P8_RGB565A = 5, IMAGE_P4_RGB565 = 6, IMAGE_P4_RGB565A = 3,
};
typedef struct {
    uint8_t format;
    uint8_t flags;
    int16_t color_count;
    uint16_t width;
    uint16_t height;
    int stride;
    void *data;
    uint16_t *palette;
    /* simulator only */
    char const *sim_name;
    uint8_t const *sim_alpha;       /* 1 = drawn, 0 = transparent */
} image_t;
typedef image_t bopti_image_t;

enum { DIMAGE_NONE = 0x00, DIMAGE_NOCLIP = 0x01 };
void dimage(int x, int y, bopti_image_t const *image);
void dsubimage(int x, int y, bopti_image_t const *image, int left, int top, int width, int height, int flags);

#endif
