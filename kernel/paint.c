#include <stdint.h>
#include "paint.h"
#include "ui.h"
#include "wm.h"
#include "console.h"
#include "kstring.h"
#include "fs.h"
#include "pit.h"
#include "gui.h"

#define PC_W 480
#define PC_H 300
#define PC_TOOL 48
#define PC_STATUS 24
#define PC_HEADER "P6\n480 300\n255\n"

static int paint_id = -1;
static uint32_t pc_canvas[PC_W * PC_H];
static uint8_t pc_rgb[PC_W * PC_H * 3];
static uint8_t pc_out[sizeof(PC_HEADER) - 1 + PC_W * PC_H * 3];
static int pc_inited;
static int pc_col = 0, pc_brush = 1, pc_erase;
static int pc_last_x, pc_last_y, pc_have_last;
static char pc_msg[56];
static uint64_t pc_msg_until;

static const uint32_t pc_cols[8] = {
    0x111827, 0xFFFFFF, 0xEF4444, 0xF97316, 0xFACC15, 0x22C55E, 0x3B82F6, 0xA855F7
};
static const int pc_radii[3] = { 0, 1, 2 };
static const char *const pc_size_lbl[3] = { "1", "3", "5" };

static void pc_geom(int w, int h, int *cx, int *cy) {
    *cx = (w - PC_W) / 2;
    if (*cx < 0) *cx = 0;
    int avail = h - PC_TOOL - PC_STATUS;
    *cy = PC_TOOL + (avail - PC_H) / 2;
    if (*cy < PC_TOOL + 4) *cy = PC_TOOL + 4;
}

static void pc_fill_white(void) {
    for (int i = 0; i < PC_W * PC_H; i++) pc_canvas[i] = 0xFFFFFF;
}

static void pc_init(void) {
    if (pc_inited) return;
    pc_inited = 1;
    pc_fill_white();
    uint32_t sz = 0;
    if (fs_size("painting.ppm", &sz) == 0 && sz == sizeof(pc_out)) {
        if (fs_read("painting.ppm", pc_out, sz, NULL) == FS_OK &&
            !memcmp(pc_out, PC_HEADER, sizeof(PC_HEADER) - 1)) {
            const uint8_t *d = pc_out + sizeof(PC_HEADER) - 1;
            for (int i = 0; i < PC_W * PC_H; i++) {
                pc_canvas[i] = ((uint32_t)d[i * 3] << 16) | ((uint32_t)d[i * 3 + 1] << 8) | d[i * 3 + 2];
            }
        }
    }
}

static void pc_disc(int cx, int cy, int r, uint32_t col) {
    for (int dy = -r; dy <= r; dy++) {
        for (int dx = -r; dx <= r; dx++) {
            if (r > 0 && dx * dx + dy * dy > r * r + 1) continue;
            int x = cx + dx, y = cy + dy;
            if (x >= 0 && x < PC_W && y >= 0 && y < PC_H) pc_canvas[y * PC_W + x] = col;
        }
    }
}

static void pc_line(int x0, int y0, int x1, int y1, int r, uint32_t col) {
    int dx = x1 - x0, dy = y1 - y0;
    int adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
    int steps = adx > ady ? adx : ady;
    if (steps < 1) steps = 1;
    if (steps > 1600) return;
    for (int i = 0; i <= steps; i++) {
        int x = x0 + dx * i / steps;
        int y = y0 + dy * i / steps;
        pc_disc(x, y, r, col);
    }
}

static void pc_set_msg(const char *m) {
    int i = 0; while (m[i] && i < 55) { pc_msg[i] = m[i]; i++; }
    pc_msg[i] = 0;
    pc_msg_until = pit_ticks() + 300;
}

static void pc_save(void) {
    for (int i = 0; i < PC_W * PC_H; i++) {
        uint32_t c = pc_canvas[i];
        pc_rgb[i * 3] = (uint8_t)((c >> 16) & 255);
        pc_rgb[i * 3 + 1] = (uint8_t)((c >> 8) & 255);
        pc_rgb[i * 3 + 2] = (uint8_t)(c & 255);
    }
    memcpy(pc_out, PC_HEADER, sizeof(PC_HEADER) - 1);
    memcpy(pc_out + sizeof(PC_HEADER) - 1, pc_rgb, PC_W * PC_H * 3);
    int rc = fs_write("painting.ppm", pc_out, (uint32_t)sizeof(pc_out));
    if (rc == FS_OK) { pc_set_msg("Saved painting.ppm (480x300)"); gui_refresh_files(); }
    else pc_set_msg(fs_strerror(rc));
}

static void pc_local(int mx, int my, int *cx, int *cy) {
    int ox, oy;
    int wx, wy, ww, wh;
    if (!wm_rect(paint_id, &wx, &wy, &ww, &wh)) { *cx = -1; *cy = -1; return; }
    int lx = mx - wx - 1, ly = my - wy - WM_TITLE_H;
    int w = ww - 2, h = wh - WM_TITLE_H - 1;
    pc_geom(w, h, &ox, &oy);
    int px = lx - ox, py = ly - oy;
    if (px < 0 || py < 0 || px >= PC_W || py >= PC_H) { *cx = -1; *cy = -1; return; }
    *cx = px; *cy = py;
}

static void paint_motion(int mx, int my) {
    if (paint_id < 0 || !wm_is_open_as(paint_id, "Paint")) return;
    if (wm_focused() != paint_id) return;
    int px, py; pc_local(mx, my, &px, &py);
    if (px < 0) { pc_have_last = 0; return; }
    int r = pc_radii[pc_brush];
    uint32_t col = pc_erase ? 0xFFFFFF : pc_cols[pc_col];
    if (!pc_have_last) {
        pc_disc(px, py, r, col);
    } else {
        pc_line(pc_last_x, pc_last_y, px, py, r, col);
    }
    pc_last_x = px; pc_last_y = py; pc_have_last = 1;
}

static void pc_draw(int id, int x, int y, int w, int h) {
    (void)id;
    const ui_theme_t *t = ui_theme();
    pc_init();

    /* toolbar */
    console_rect(x, y, w, PC_TOOL, t->content2);
    console_rect(x, y + PC_TOOL - 1, w, 1, t->border);

    for (int i = 0; i < 8; i++) {
        int sx = x + 10 + i * 24, sy = y + 12;
        int hov = ui_hover(sx - 2, sy - 2, 24, 24);
        uint32_t c = pc_cols[i];
        console_round(sx, sy, 20, 20, 6, c);
        if (i == pc_col && !pc_erase)
            console_round_border(sx - 1, sy - 1, 22, 22, 7, 2, t->accent, 255);
        else if (hov)
            console_round_border(sx - 1, sy - 1, 22, 22, 7, 1, t->border2, 255);
        else
            console_round_border(sx, sy, 20, 20, 6, 1, 0x000000, 70);
    }
    for (int i = 0; i < 3; i++) {
        int bx = x + 210 + i * 32, by = y + 11;
        ui_button(bx, by, 28, 26, pc_size_lbl[i],
                  pc_brush == i ? UI_BTN_PRIMARY : UI_BTN_NORMAL, ui_hover(bx, by, 28, 26));
    }
    int ex = x + 306, ey = y + 9;
    ui_button(ex, ey, 56, 30, "Erase", pc_erase ? UI_BTN_PRIMARY : UI_BTN_NORMAL, ui_hover(ex, ey, 56, 30));
    int clx = x + 368;
    ui_button(clx, ey, 56, 30, "Clear", UI_BTN_NORMAL, ui_hover(clx, ey, 56, 30));
    int svx = x + 430;
    ui_button(svx, ey, 58, 30, "Save", UI_BTN_PRIMARY, ui_hover(svx, ey, 58, 30));

    /* canvas */
    int ox, oy; pc_geom(w, h, &ox, &oy);
    int sx0 = x + ox, sy0 = y + oy;
    console_rect(sx0 - 2, sy0 - 2, PC_W + 4, PC_H + 4, t->border2);
    console_blit_region(pc_canvas, PC_W, sx0, sy0, PC_W, PC_H);
    console_rect(sx0, sy0, PC_W, 1, 0xFFFFFF);
    console_rect_alpha(sx0, sy0, PC_W, 1, 0x000000, 26);

    /* status */
    int sty = y + h - PC_STATUS;
    console_rect(x, sty, w, PC_STATUS, t->content2);
    console_rect(x, sty, w, 1, t->border);
    if (pc_msg[0] && pit_ticks() < pc_msg_until) {
        ui_text(x + 14, sty + 8, pc_msg, t->success_text, 1);
    } else {
        char sb[64]; int p = 0;
        const char *a = pc_erase ? "Eraser  |  " : "Brush  |  ";
        while (*a) sb[p++] = *a++;
        int px = pc_radii[pc_brush] * 2 + 1;
        sb[p++] = (char)('0' + px);
        const char *b = " px  |  Drag to paint, Save writes painting.ppm";
        while (*b) sb[p++] = *b++;
        sb[p] = 0;
        ui_text(x + 14, sty + 8, sb, t->text_dim, 1);
    }
}

static void pc_click(int id, int lx, int ly) {
    (void)id;
    int wx, wy, ww, wh;
    if (!wm_rect(paint_id, &wx, &wy, &ww, &wh)) return;
    int w = ww - 2, h = wh - WM_TITLE_H - 1;
    pc_have_last = 0;
    if (ly < PC_TOOL) {
        if (ly >= 8 && ly < 42) {
            for (int i = 0; i < 8; i++) {
                int sx = 10 + i * 24;
                if (lx >= sx - 2 && lx < sx + 22) { pc_col = i; pc_erase = 0; return; }
            }
            for (int i = 0; i < 3; i++) {
                int bx = 210 + i * 32;
                if (lx >= bx && lx < bx + 28) { pc_brush = i; return; }
            }
            if (lx >= 306 && lx < 362) { pc_erase = 1; return; }
            if (lx >= 368 && lx < 424) { pc_fill_white(); return; }
            if (lx >= 430 && lx < 488) { pc_save(); return; }
        }
        return;
    }
    int ox, oy; pc_geom(w, h, &ox, &oy);
    int px = lx - ox, py = ly - oy;
    if (px < 0 || py < 0 || px >= PC_W || py >= PC_H) return;
    int r = pc_radii[pc_brush];
    uint32_t col = pc_erase ? 0xFFFFFF : pc_cols[pc_col];
    pc_disc(px, py, r, col);
    pc_last_x = px; pc_last_y = py; pc_have_last = 1;
}

static void pc_key(int id, int k) {
    (void)id;
    if (k == 's' || k == 'S') pc_save();
    else if (k == 'c' || k == 'C') pc_fill_white();
    else if (k == 'e' || k == 'E') pc_erase = !pc_erase;
}

int paintwin_id(void) { return paint_id; }

int paintwin_open(void) {
    if (paint_id >= 0 && wm_is_open_as(paint_id, "Paint")) { wm_focus(paint_id); return paint_id; }
    paint_id = -1;
    pc_init();
    pc_have_last = 0;
    paint_id = wm_open("Paint", 360, 130, 552, 424, pc_draw, pc_key, pc_click);
    wm_set_icon(paint_id, UI_ICON_PAINT);
    wm_set_motion(paint_motion);
    return paint_id;
}
