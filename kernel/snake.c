#include <stdint.h>
#include "snake.h"
#include "ui.h"
#include "wm.h"
#include "console.h"
#include "kstring.h"
#include "keyboard.h"

#define SN_COLS 24
#define SN_ROWS 16
#define SN_CELL 24
#define SN_W (SN_COLS * SN_CELL)
#define SN_H (SN_ROWS * SN_CELL)
#define SN_TOOL 46
#define SN_MAX 512

static int snake_id = -1;
static int snx[SN_MAX], sny[SN_MAX], sn_len;
static int ndx, ndy, sdx, sdy;
static int food_x, food_y;
static int score, sstate;   /* 0 ready, 1 running, 2 paused, 3 over */
static int acc, step_ticks;
static unsigned int rng = 0x1234567u;

static void spawn_food(void) {
    for (int tries = 0; tries < 600; tries++) {
        rng = rng * 1103515245u + 12345u;
        int fx = (int)((rng >> 16) % SN_COLS);
        rng = rng * 1103515245u + 12345u;
        int fy = (int)((rng >> 16) % SN_ROWS);
        int hit = 0;
        for (int i = 0; i < sn_len; i++) if (snx[i] == fx && sny[i] == fy) { hit = 1; break; }
        if (!hit) { food_x = fx; food_y = fy; return; }
    }
    food_x = 12; food_y = 4;
}

static void snake_reset(void) {
    sn_len = 3;
    snx[0] = 6; sny[0] = 8;
    snx[1] = 5; sny[1] = 8;
    snx[2] = 4; sny[2] = 8;
    ndx = 1; ndy = 0; sdx = 1; sdy = 0;
    score = 0; step_ticks = 6; acc = 0; sstate = 0;
    food_x = 16; food_y = 8;
}

static void snake_step_dir(int dx, int dy) {
    if (dx == -ndx && dy == -ndy) return;
    if (dx == ndx && dy == ndy) return;
    ndx = dx; ndy = dy;
}

static int snake_step(void) {
    sdx = ndx; sdy = ndy;
    int nx = snx[0] + sdx, ny = sny[0] + sdy;
    if (nx < 0 || nx >= SN_COLS || ny < 0 || ny >= SN_ROWS) { sstate = 3; return 1; }
    int grow = (nx == food_x && ny == food_y);
    int limit = grow ? sn_len : sn_len - 1;
    for (int i = 0; i < limit; i++)
        if (snx[i] == nx && sny[i] == ny) { sstate = 3; return 1; }
    /* Only get longer when food is eaten; otherwise the tail moves up. */
    if (grow && sn_len < SN_MAX) sn_len++;
    for (int i = sn_len - 1; i > 0; i--) { snx[i] = snx[i - 1]; sny[i] = sny[i - 1]; }
    snx[0] = nx; sny[0] = ny;
    if (grow) {
        score += 10;
        if (step_ticks > 2) step_ticks--;
        spawn_food();
    }
    return 1;
}

static int snake_tick(void) {
    if (snake_id < 0 || !wm_is_open_as(snake_id, "Snake")) return 0;
    if (sstate != 1) return 0;
    if (++acc < step_ticks) return 0;
    acc = 0;
    return snake_step();
}

static void snake_geom(int w, int h, int *ox, int *oy) {
    *ox = (w - SN_W) / 2;
    if (*ox < 0) *ox = 0;
    *oy = SN_TOOL + (h - SN_TOOL - SN_H) / 2;
    if (*oy < SN_TOOL + 2) *oy = SN_TOOL + 2;
}

static void snake_draw(int id, int x, int y, int w, int h) {
    (void)id;
    const ui_theme_t *t = ui_theme();

    /* toolbar */
    console_rect(x, y, w, SN_TOOL, t->content2);
    console_rect(x, y + SN_TOOL - 1, w, 1, t->border);
    const char *pl = (sstate == 1) ? "Pause" : (sstate == 2 ? "Resume" : "Start");
    ui_button(x + 10, y + 8, 84, 30, pl, UI_BTN_PRIMARY, ui_hover(x + 10, y + 8, 84, 30));
    ui_button(x + 100, y + 8, 84, 30, "Restart", UI_BTN_SOFT, ui_hover(x + 100, y + 8, 84, 30));

    char sb[40]; int p = 0;
    const char *s1 = "Score: "; while (*s1) sb[p++] = *s1++;
    p += ui_itoa(score, sb + p);
    const char *s2 = "   Length: "; while (*s2) sb[p++] = *s2++;
    p += ui_itoa(sn_len, sb + p);
    sb[p] = 0;
    ui_text(x + 204, y + 16, sb, t->text, 2);
    const char *hint = "Arrows / WASD to steer";
    ui_text_fit_r(x + w - 14, y + 20, w - 220 - ui_text_w(sb, 2) - 20, hint, t->text_mute, 1);

    /* board */
    int ox, oy; snake_geom(w, h, &ox, &oy);
    int bx = x + ox, by = y + oy;
    console_rect(bx - 2, by - 2, SN_W + 4, SN_H + 4, t->border2);
    uint32_t c1 = t->well;
    uint32_t c2 = ui_mix(t->well, t->dark ? 0xFFFFFF : 0x000000, t->dark ? 9 : 12);
    for (int r = 0; r < SN_ROWS; r++) {
        for (int c = 0; c < SN_COLS; c++) {
            console_rect(bx + c * SN_CELL, by + r * SN_CELL, SN_CELL, SN_CELL,
                         ((r + c) & 1) ? c2 : c1);
        }
    }

    /* food */
    int fx = bx + food_x * SN_CELL + SN_CELL / 2;
    int fy = by + food_y * SN_CELL + SN_CELL / 2;
    console_circle_alpha(fx, fy, 10, 0xF87171, 60);
    console_circle(fx, fy, 7, 0xEF4444);
    console_circle_alpha(fx - 2, fy - 2, 3, 0xFFFFFF, 160);

    /* snake body, tail first so the head is on top */
    for (int i = sn_len - 1; i >= 0; i--) {
        int px = bx + snx[i] * SN_CELL;
        int py = by + sny[i] * SN_CELL;
        int mixv = sn_len > 1 ? (i * 190) / (sn_len - 1) : 0;
        uint32_t col = ui_mix(0x4ADE80, 0x15803D, mixv);
        if (i == 0) col = 0x86EFAC;
        console_round(px + 2, py + 2, SN_CELL - 4, SN_CELL - 4, 6, col);
        if (i == 0) {
            console_round_border(px + 2, py + 2, SN_CELL - 4, SN_CELL - 4, 6, 1, 0xFFFFFF, 120);
            int ex = px + SN_CELL / 2 + sdx * 4, ey = py + SN_CELL / 2 + sdy * 4;
            int px1 = ex - sdy * 4, py1 = ey - sdx * 4;
            int px2 = ex + sdy * 4, py2 = ey + sdx * 4;
            console_circle(px1, py1, 2, 0x0B1220);
            console_circle(px2, py2, 2, 0x0B1220);
        }
    }

    if (sstate != 1) {
        console_rect_alpha(bx, by, SN_W, SN_H, 0x050A14, t->dark ? 135 : 105);
        int cx = bx + SN_W / 2, cy = by + SN_H / 2;
        if (sstate == 3) {
            ui_text_c(cx, cy - 38, "GAME OVER", 0xFF8A84, 4);
            char os[48]; int q = 0;
            const char *a = "Final score: "; while (*a) os[q++] = *a++;
            q += ui_itoa(score, os + q);
            os[q] = 0;
            ui_text_c(cx, cy + 4, os, 0xF6FAFF, 2);
            ui_text_c(cx, cy + 34, "Press Space or Start to play again", 0xC7D6EA, 1);
        } else if (sstate == 2) {
            ui_text_c(cx, cy - 20, "PAUSED", 0xF6FAFF, 3);
            ui_text_c(cx, cy + 14, "Press Space or Resume to continue", 0xC7D6EA, 1);
        } else {
            ui_text_c(cx, cy - 54, "SNAKE", 0x86EFAC, 4);
            ui_text_c(cx, cy - 4, "Eat the food and avoid walls and yourself", 0xC7D6EA, 1);
            ui_text_c(cx, cy + 18, "Arrows or WASD to steer  |  Space to start", 0xC7D6EA, 1);
            ui_text_c(cx, cy + 56, "Press Space or Start", 0xF6FAFF, 2);
        }
    }
}

static void snake_click(int id, int lx, int ly) {
    (void)id;
    if (!wm_rect(snake_id, 0, 0, 0, 0) && snake_id < 0) return;
    if (ly >= 8 && ly < 38) {
        if (lx >= 10 && lx < 94) {
            if (sstate == 1) sstate = 2;
            else if (sstate == 0 || sstate == 2) sstate = 1;
            else { snake_reset(); sstate = 1; }
            return;
        }
        if (lx >= 100 && lx < 184) { snake_reset(); sstate = 1; return; }
    }
}

static void snake_key(int id, int k) {
    (void)id;
    if (k == KEY_UP || k == 'w' || k == 'W') {
        if (sstate == 3) { snake_reset(); sstate = 1; }
        else if (sstate == 0) sstate = 1;
        snake_step_dir(0, -1);
    } else if (k == KEY_DOWN || k == 's' || k == 'S') {
        if (sstate == 3) { snake_reset(); sstate = 1; }
        else if (sstate == 0) sstate = 1;
        snake_step_dir(0, 1);
    } else if (k == KEY_LEFT || k == 'a' || k == 'A') {
        if (sstate == 3) { snake_reset(); sstate = 1; }
        else if (sstate == 0) sstate = 1;
        snake_step_dir(-1, 0);
    } else if (k == KEY_RIGHT || k == 'd' || k == 'D') {
        if (sstate == 3) { snake_reset(); sstate = 1; }
        else if (sstate == 0) sstate = 1;
        snake_step_dir(1, 0);
    } else if (k == ' ' || k == '\n') {
        if (sstate == 1) sstate = 2;
        else if (sstate == 0 || sstate == 2) sstate = 1;
        else { snake_reset(); sstate = 1; }
    } else if (k == 'r' || k == 'R') {
        snake_reset(); sstate = 1;
    } else if (k == 'p' || k == 'P') {
        if (sstate == 1) sstate = 2; else if (sstate == 2) sstate = 1;
    }
}

int snake_open(void) {
    if (snake_id >= 0 && wm_is_open_as(snake_id, "Snake")) { wm_focus(snake_id); return snake_id; }
    snake_id = -1;
    snake_reset();
    snake_id = wm_open("Snake", 332, 130, 616, 486, snake_draw, snake_key, snake_click);
    wm_set_icon(snake_id, UI_ICON_SNAKE);
    wm_set_tick(snake_tick);
    return snake_id;
}
