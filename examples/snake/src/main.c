/* Snake: eat the apples, don't hit the walls or yourself.

   Shows: a game loop timed with cg_ms(), sprites cut from one PNG
   (assets/sprites.png), and a best score kept in a save file.
   Keys: arrows turn, EXE starts, BACK quits. */

#include "cg.h"
#include <stdio.h>

/* The playing field: 33 x 16 cells of 12 px under the title bar */
#define CELL   12
#define COLS   33
#define ROWS   16
#define TOP    30
#define MAXLEN (COLS * ROWS)

/* The sprites: one PNG with three 12 x 12 pictures side by side */
extern bopti_image_t img_sprites;
enum { SPR_HEAD = 0, SPR_BODY = 1, SPR_APPLE = 2 };

static void sprite(int which, int col, int row)
{
    dsubimage(col * CELL, TOP + row * CELL, &img_sprites, which * CELL, 0, CELL, CELL, DIMAGE_NONE);
}

/* Small random numbers. Our own, so the simulator and the calculator agree. */
static uint32_t seed = 1;
static int random_below(int n)
{
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return (int)(seed % (uint32_t)n);
}

/* The game. Small arrays like these are fine as globals (a few KB). */
static int8_t snake_x[MAXLEN], snake_y[MAXLEN];   /* [0] is the head */
static int length, dir_x, dir_y, next_x, next_y;
static int apple_x, apple_y, score, best;

static bool on_snake(int x, int y)
{
    for(int i = 0; i < length; i++)
        if(snake_x[i] == x && snake_y[i] == y)
            return true;
    return false;
}

static void place_apple(void)
{
    do {
        apple_x = random_below(COLS);
        apple_y = random_below(ROWS);
    } while(on_snake(apple_x, apple_y));
}

static void new_game(void)
{
    seed = cg_ms() | 1;     /* a different game each time */
    length = 3;
    for(int i = 0; i < length; i++) {
        snake_x[i] = COLS / 2 - i;
        snake_y[i] = ROWS / 2;
    }
    dir_x = next_x = 1;
    dir_y = next_y = 0;
    score = 0;
    place_apple();
}

/* One move. Returns false when the snake hits something. */
static bool step(void)
{
    dir_x = next_x;
    dir_y = next_y;
    int x = snake_x[0] + dir_x, y = snake_y[0] + dir_y;
    if(x < 0 || x >= COLS || y < 0 || y >= ROWS)
        return false;
    bool eat = (x == apple_x && y == apple_y);
    /* the tail moves away this step unless we grow */
    int keep = eat ? length : length - 1;
    for(int i = 0; i < keep; i++)
        if(snake_x[i] == x && snake_y[i] == y)
            return false;
    if(eat && length < MAXLEN)
        length++;
    for(int i = length - 1; i > 0; i--) {
        snake_x[i] = snake_x[i - 1];
        snake_y[i] = snake_y[i - 1];
    }
    snake_x[0] = x;
    snake_y[0] = y;
    if(eat) {
        score++;
        place_apple();
    }
    return true;
}

static void draw_game(void)
{
    ui_frame("Snake");
    text_right(DWIDTH - 8, 6, C_WHITE, &font_s, "Score %d   Best %d", score, best);
    drect(0, TOP + ROWS * CELL, DWIDTH - 1, DHEIGHT - 1, CG_DIM);  /* floor under the field */
    sprite(SPR_APPLE, apple_x, apple_y);
    for(int i = length - 1; i >= 0; i--)
        sprite(i == 0 ? SPR_HEAD : SPR_BODY, snake_x[i], snake_y[i]);
}

/* A centred box over the field, for the title and game-over screens */
static void draw_box(char const *title, char const *line, char const *hint)
{
    int x0 = 78, y0 = 62, x1 = DWIDTH - 79, y1 = 170;
    drect(x0, y0, x1, y1, CG_BG);
    drect_border(x0, y0, x1, y1, C_NONE, 2, CG_BAR);
    text_center(DWIDTH / 2, y0 + 14, CG_FG, &font_l, "%s", title);
    text_center(DWIDTH / 2, y0 + 50, CG_FG, &font_m, "%s", line);
    text_center(DWIDTH / 2, y0 + 80, CG_DIM, &font_s, "%s", hint);
}

/* Once per game: save the best score if it was beaten.
   File calls are slow (tens of ms), so never every frame. */
static void game_over(void)
{
    if(score > best) {
        best = score;
        save_write("SNAKE.SAV", &best, sizeof best);
    }
}

int main(void)
{
    if(!cg_init())
        return 1;

    /* The best score: read once at start. No file yet = 0. */
    if(save_read("SNAKE.SAV", &best, sizeof best) != sizeof best)
        best = 0;

    enum { TITLE, PLAY, OVER } state = TITLE;
    uint32_t next_step = 0;
    char line[40];

    new_game();
    while(1) {
        keys_update();
        if(key_pressed(K_BACK))
            break;

        if(state == PLAY) {
            /* Turn, but never straight back into yourself */
            if(key_pressed(K_UP)    && dir_y == 0) { next_x = 0;  next_y = -1; }
            if(key_pressed(K_DOWN)  && dir_y == 0) { next_x = 0;  next_y = 1;  }
            if(key_pressed(K_LEFT)  && dir_x == 0) { next_x = -1; next_y = 0;  }
            if(key_pressed(K_RIGHT) && dir_x == 0) { next_x = 1;  next_y = 0;  }

            /* Move at a fixed pace, a little faster as the snake grows */
            if((int32_t)(cg_ms() - next_step) >= 0) {
                int pace = 140 - 3 * score;
                next_step = cg_ms() + (pace < 60 ? 60 : pace);
                if(!step()) {
                    state = OVER;
                    game_over();
                }
            }
        }
        else if(key_pressed(K_EXE) || key_pressed(K_OK)) {
            new_game();
            state = PLAY;
            next_step = cg_ms();
        }

        draw_game();
        if(state == TITLE)
            draw_box("Snake", "Eat the apples", "EXE: play     BACK: quit");
        if(state == OVER) {
            snprintf(line, sizeof line, score == best && score > 0 ? "New best: %d" : "Score: %d", score);
            draw_box("Game over", line, "EXE: again     BACK: quit");
        }
        dupdate();
        cg_sleep_ms(10);
    }

    cg_quit();
    return 0;
}
