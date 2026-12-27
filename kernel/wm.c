#include <stdint.h>
#include <stddef.h>
#include "wm.h"
#include "ui.h"
#include "console.h"
#include "kstring.h"
#include "pit.h"

#define WIN_R 6
#define WIN_RMAX 10
#define BTN_R 6

struct win {
    int used;
    char title[32];
    int x, y, w, h;
    wm_draw_fn draw; wm_key_fn key; wm_click_fn click;
    int z;
    int maximized;
    int old_x, old_y, old_w, old_h;
    int icon;
};
static struct win wins[WM_MAX];
static uint8_t minimized[WM_MAX];
static int zc;
static uint32_t col_bg = 0x0E1626, col_panel = 0x16223A, col_fg = 0xE8F0FA, col_accent = 0x3DA5F4;
static int dragging = -1, drag_dx, drag_dy;
static int dock_edge = DOCK_EDGE_BOTTOM;
static int style_mode = WM_STYLE_CASPIAN;
static wm_motion_fn motion_cb;
static wm_tick_fn tick_cb;
void wm_set_motion(wm_motion_fn fn) { motion_cb = fn; }
void wm_set_tick(wm_tick_fn fn) { tick_cb = fn; }
int wm_tick(void) { return tick_cb ? tick_cb() : 0; }
static uint64_t last_title_click = 0;
static int last_title_win = -1;
/* Incremented on every change that can move, open, close, restyle or
 * re-focus a window. The desktop loop uses it to decide whether a key or
 * click only repainted window content or needs a whole-scene redraw. */
static uint32_t wm_gen = 1;
uint32_t wm_generation(void) { return wm_gen; }

void wm_set_theme(uint32_t bg, uint32_t panel, uint32_t fg, uint32_t accent) {
    col_bg = bg; col_panel = panel; col_fg = fg; col_accent = accent;
    wm_gen++;
}
void wm_get_theme(uint32_t *bg, uint32_t *panel, uint32_t *fg, uint32_t *accent) {
    if (bg) *bg = col_bg;
    if (panel) *panel = col_panel;
    if (fg) *fg = col_fg;
    if (accent) *accent = col_accent;
}
static void wm_relayout(void);
void wm_set_dock_edge(int edge) {
    int ne = dock_edge_valid(edge) ? edge : DOCK_EDGE_BOTTOM;
    if (ne != dock_edge) { dock_edge = ne; wm_gen++; }
    wm_relayout();
}
int wm_dock_edge(void) { return dock_edge; }
int wm_effective_dock_edge(void) {
    return style_mode == WM_STYLE_WIN10 ? DOCK_EDGE_BOTTOM : dock_edge;
}
void wm_set_style(int style) {
    if (style < 0 || style >= WM_STYLE_COUNT) style = WM_STYLE_CASPIAN;
    if (style != style_mode) wm_gen++;
    style_mode = style;
    wm_relayout();
}
int wm_style(void) { return style_mode; }
int wm_menubar_h(void) { return style_mode == WM_STYLE_WIN10 ? 0 : WM_MENUBAR_H; }
static void wm_relayout(void) {
    int ax, ay, aw, ah;
    wm_work_area(&ax, &ay, &aw, &ah);
    for (int i = 0; i < WM_MAX; i++) {
        if (!wins[i].used) continue;
        struct win *w = &wins[i];
        if (w->maximized) {
            w->x = ax; w->y = ay; w->w = aw; w->h = ah;
        }
        if (!w->maximized) {
            if (w->x + w->w > ax + aw - 8) w->x = ax + aw - w->w - 8;
            if (w->x < ax + 8) w->x = ax + 8;
            if (w->y + w->h > ay + ah - 8) w->y = ay + ah - w->h - 8;
            if (w->y < ay + 8) w->y = ay + 8;
        }
        if (w->old_x + w->old_w > ax + aw - 8) w->old_x = ax + aw - w->old_w - 8;
        if (w->old_x < ax + 8) w->old_x = ax + 8;
        if (w->old_y + w->old_h > ay + ah - 8) w->old_y = ay + ah - w->old_h - 8;
        if (w->old_y < ay + 8) w->old_y = ay + 8;
    }
}
void wm_work_area(int *x, int *y, int *w, int *h) {
    dock_work_area(console_width(), console_height(), wm_menubar_h(),
                   wm_effective_dock_edge(), x, y, w, h);
}

int wm_count(void) { int n = 0; for (int i = 0; i < WM_MAX; i++) if (wins[i].used) n++; return n; }
const char *wm_title(int id) { return (id >= 0 && id < WM_MAX && wins[id].used) ? wins[id].title : ""; }
int wm_rect(int id, int *x, int *y, int *w, int *h) {
    if (id < 0 || id >= WM_MAX || !wins[id].used) return 0;
    if (x) *x = wins[id].x;
    if (y) *y = wins[id].y;
    if (w) *w = wins[id].w;
    if (h) *h = wins[id].h;
    return 1;
}
int wm_icon(int id) { return (id >= 0 && id < WM_MAX && wins[id].used) ? wins[id].icon : -1; }
void wm_set_icon(int id, int icon) {
    if (id >= 0 && id < WM_MAX && wins[id].used && wins[id].icon != icon) {
        wins[id].icon = icon; wm_gen++;
    }
}

int wm_open(const char *title, int x, int y, int w, int h,
            wm_draw_fn draw, wm_key_fn key, wm_click_fn click) {
    int ax, ay, aw, ah;
    wm_work_area(&ax, &ay, &aw, &ah);
    int minx = ax + 8, miny = ay + 8;
    int maxw = aw - 16;
    int maxh = ah - 16;
    if (maxw < 1) maxw = aw;
    if (maxh < WM_TITLE_H + 32) maxh = ah;
    if (w > maxw) w = maxw;
    if (h > maxh) h = maxh;
    if (w < 1) w = 1;
    if (h < 1) h = 1;
    int maxx = ax + aw - w - 8;
    int maxy = ay + ah - h - 8;
    if (maxx < minx) maxx = minx;
    if (maxy < miny) maxy = miny;
    if (x < minx) x = minx;
    if (x > maxx) x = maxx;
    if (y < miny) y = miny;
    if (y > maxy) y = maxy;

    for (int i = 0; i < WM_MAX; i++) if (!wins[i].used) {
        wins[i].used = 1; wins[i].x = x; wins[i].y = y; wins[i].w = w; wins[i].h = h;
        wins[i].draw = draw; wins[i].key = key; wins[i].click = click;
        wins[i].icon = -1;
        int n = 0;
        if (title) while (title[n] && n < 31) { wins[i].title[n] = title[n]; n++; }
        wins[i].title[n] = 0;
        wins[i].z = ++zc; minimized[i] = 0; wins[i].maximized = 0;
        wm_gen++;
        return i;
    }
    return -1;
}
void wm_close(int id) {
    if (id >= 0 && id < WM_MAX) {
        if (wins[id].used) wm_gen++;
        wins[id].used = 0; minimized[id] = 0; wins[id].maximized = 0; wins[id].icon = -1;
        if (dragging == id) dragging = -1;
    }
}
void wm_close_all(void) {
    for (int i = 0; i < WM_MAX; i++) {
        if (wins[i].used) wm_gen++;
        wins[i].used = 0; minimized[i] = 0; wins[i].maximized = 0; wins[i].icon = -1;
    }
    dragging = -1; last_title_win = -1;
}
void wm_focus(int id) {
    if (id >= 0 && id < WM_MAX && wins[id].used) { wins[id].z = ++zc; wm_gen++; }
}
int wm_focused(void) {
    int best = -1, bz = -1;
    for (int i = 0; i < WM_MAX; i++) if (wins[i].used && !minimized[i] && wins[i].z > bz) { bz = wins[i].z; best = i; }
    return best;
}

/* ---- chrome drawing -------------------------------------------------- */

#define MAC_R 10

static int control_rect(struct win *w, int which, int *x, int *y, int *width, int *height) {
    if (w->w < 150) return 0;
    if (style_mode == WM_STYLE_MACOS) {
        int slot = which == 0 ? 0 : (which == 1 ? 2 : 1); /* close, minimize, maximize */
        *x = w->x + 10 + slot * 22;
        *y = w->y + 6;
        *width = 20;
        *height = 24;
        return 1;
    }
    if (style_mode == WM_STYLE_WIN10) {
        *x = w->x + w->w - (which + 1) * 46;
        *y = w->y;
        *width = 46;
        *height = WM_TITLE_H;
        return 1;
    }
    *x = w->x + w->w - (which + 1) * 34;
    *y = w->y;
    *width = 34;
    *height = WM_TITLE_H;
    return 1;
}

static int control_at(struct win *w, int which, int mx, int my) {
    int x, y, width, height;
    return control_rect(w, which, &x, &y, &width, &height) &&
           mx >= x && my >= y && mx < x + width && my < y + height;
}

static void draw_control(struct win *w, int which, int focused, int hovered) {
    int x, y, width, height;
    if (!control_rect(w, which, &x, &y, &width, &height)) return;
    const ui_theme_t *t = ui_theme();
    uint32_t fg = focused ? t->title_fg : t->title_dim;
    int cx = x + width / 2, cy = y + height / 2;
    if (style_mode == WM_STYLE_MACOS) {
        uint32_t base;
        if (which == 0) base = focused ? 0xFF5F57 : (t->dark ? 0x4C566B : 0xD5DAE3);
        else if (which == 2) base = focused ? 0xFEBC2E : (t->dark ? 0x4C566B : 0xD5DAE3);
        else base = focused ? 0x28C840 : (t->dark ? 0x4C566B : 0xD5DAE3);
        if (hovered && focused) {
            if (which == 0) base = 0xFF7B74;
            else if (which == 2) base = 0xFFCE55;
            else base = 0x4BD85E;
        }
        console_circle_alpha(cx, cy + 1, 7, 0x000000, focused ? 40 : 24);
        console_circle(cx, cy, 6, base);
        if (hovered && focused) {
            uint32_t gl = which == 0 ? 0x6E0B06 : (which == 2 ? 0x7A4D00 : 0x0A5A12);
            if (which == 0) {
                console_line(cx - 3, cy - 3, cx + 3, cy + 3, 1, gl);
                console_line(cx + 3, cy - 3, cx - 3, cy + 3, 1, gl);
            } else if (which == 1) {
                console_rect(cx - 4, cy - 1, 8, 2, gl);
            } else {
                console_rect(cx - 3, cy - 3, 7, 7, gl);
                console_rect(cx - 2, cy - 2, 5, 5, base);
            }
        }
        return;
    }
    if (style_mode == WM_STYLE_WIN10) {
        if (hovered) {
            uint32_t fill = which == 0 ? 0xE81123 : (t->dark ? 0x35353C : 0xE6E8EC);
            console_rect(x, y, width, height, fill);
            if (which == 0) fg = 0xFFFFFF;
        } else {
            fg = focused ? t->title_fg : t->title_dim;
        }
        if (which == 0) {
            console_line(cx - 5, cy - 5, cx + 5, cy + 5, 1, fg);
            console_line(cx + 5, cy - 5, cx - 5, cy + 5, 1, fg);
        } else if (which == 1 && w->maximized) {
            console_round_border(cx - 2, cy - 5, 8, 8, 1, 1, fg, 255);
            console_round_border(cx - 5, cy - 2, 8, 8, 1, 1, fg, 255);
        } else if (which == 1) {
            console_round_border(cx - 5, cy - 5, 10, 10, 1, 1, fg, 255);
        } else {
            console_rect(cx - 5, cy, 10, 1, fg);
        }
        return;
    }
    if (hovered) {
        uint32_t fill = which == 0 ? 0xC42B1C : (t->dark ? 0xFFFFFF : 0x000000);
        console_rect_alpha(x, y, width, height, fill, which == 0 ? 255 : (t->dark ? 32 : 18));
        if (which == 0) fg = 0xFFFFFF;
    }
    if (which == 0) {
        console_line(cx - 4, cy - 4, cx + 4, cy + 4, 1, fg);
        console_line(cx + 4, cy - 4, cx - 4, cy + 4, 1, fg);
    } else if (which == 1 && w->maximized) {
        console_rect_alpha(cx - 4, cy - 4, 7, 7, t->title_top, 255);
        console_rect_alpha(cx - 2, cy - 2, 7, 7, t->title_top, 255);
        console_round_border(cx - 4, cy - 4, 7, 7, 1, 1, fg, 255);
        console_round_border(cx - 2, cy - 2, 7, 7, 1, 1, fg, 255);
    } else if (which == 1) {
        console_round_border(cx - 5, cy - 4, 10, 8, 1, 1, fg, 255);
    } else {
        console_line(cx - 5, cy, cx + 5, cy, 1, fg);
    }
}

static void draw_chrome_win10(int id, int focused) {
    struct win *w = &wins[id];
    const ui_theme_t *t = ui_theme();
    int x = w->x, y = w->y, ww = w->w, wh = w->h;
    if (ww < 40 || wh < 40) return;
    uint32_t titlebg = focused ? (t->dark ? 0x22262F : 0xFFFFFF)
                               : ui_mix(t->title_top, t->content, 95);
    if (!t->dark && !focused) titlebg = ui_mix(0xF4F6F9, t->content, 60);
    uint32_t tfg = focused ? (t->dark ? 0xF2F5FA : 0x15213A) : t->title_dim;

    console_reset_clip();
    console_rect(x, y, ww, wh, titlebg);
    console_rect(x + 1, y + WM_TITLE_H, ww - 2, wh - WM_TITLE_H - 1, t->content);

    /* title */
    int tx = x + 12;
    if (w->icon >= 0) {
        ui_icon(w->icon, x + 8, y + (WM_TITLE_H - 20) / 2, 20);
        tx = x + 34;
    }
    int title_right = ww >= 150 ? x + ww - 46 * 3 - 4 : x + ww - 8;
    int tmax = title_right - tx;
    if (tmax > 0) ui_text_fit(tx, y + (WM_TITLE_H - 16) / 2, tmax, w->title, tfg, 2);

    /* content area */
    int cx = x + 1, cy = y + WM_TITLE_H, cw = ww - 2, ch = wh - WM_TITLE_H - 1;
    if (cw > 0 && ch > 0) {
        console_set_clip(cx, cy, cw, ch);
        if (w->draw) w->draw(id, cx, cy, cw, ch);
        console_reset_clip();
    }

    int mx = ui_mouse_x(), my = ui_mouse_y();
    for (int i = 2; i >= 0; i--)
        draw_control(w, i, focused, control_at(w, i, mx, my));

    /* flat 1px border, accent when focused */
    uint32_t bc = focused ? t->accent : t->border_win;
    console_rect(x, y, ww, 1, bc);
    console_rect(x, y + wh - 1, ww, 1, bc);
    console_rect(x, y, 1, wh, bc);
    console_rect(x + ww - 1, y, 1, wh, bc);
}

static void draw_chrome(int id, int focused) {
    if (style_mode == WM_STYLE_WIN10) { draw_chrome_win10(id, focused); return; }
    struct win *w = &wins[id];
    const ui_theme_t *t = ui_theme();
    int x = w->x, y = w->y, ww = w->w, wh = w->h;
    if (ww < 40 || wh < 40) return;
    int rad = style_mode == WM_STYLE_MACOS ? MAC_R : WIN_R;

    uint32_t *s = console_draw_surface();
    int st = console_stride();
    int sw = console_width(), sh = console_height();
    uint32_t snap_bl[WIN_RMAX][WIN_RMAX], snap_br[WIN_RMAX][WIN_RMAX];
    uint8_t ok_bl[WIN_RMAX][WIN_RMAX], ok_br[WIN_RMAX][WIN_RMAX];
    for (int ry = 0; ry < rad; ry++) {
        for (int cx = 0; cx < rad; cx++) {
            int py = y + wh - rad + ry;
            int pxl = x + cx, pxr = x + ww - rad + cx;
            ok_bl[ry][cx] = 0; ok_br[ry][cx] = 0;
            if (py >= 0 && py < sh) {
                if (pxl >= 0 && pxl < sw) { snap_bl[ry][cx] = s[(size_t)py * st + pxl]; ok_bl[ry][cx] = 1; }
                if (pxr >= 0 && pxr < sw) { snap_br[ry][cx] = s[(size_t)py * st + pxr]; ok_br[ry][cx] = 1; }
            }
        }
    }

    if (style_mode == WM_STYLE_MACOS) {
        console_shadow(x, y, ww, wh, rad, 10, 26, t->dark ? 150 : 80);
    } else {
        console_shadow(x, y, ww, wh, rad, 6, 16, t->dark ? 120 : 70);
    }

    if (style_mode == WM_STYLE_MACOS) {
        uint32_t bar = t->dark ? 0x232A38 : 0xECEFF4;
        uint32_t bar2 = t->dark ? 0x1D2430 : 0xE2E6EE;
        if (focused) { bar = t->dark ? 0x2A3344 : 0xF7F8FB; bar2 = t->dark ? 0x232C3B : 0xECEFF4; }
        uint32_t tt = bar, tb = bar2;
        uint32_t tfg = focused ? (t->dark ? 0xF2F6FF : 0x1B2230) : t->title_dim;
        console_round(x, y, ww, wh, rad, tt);
        console_set_clip(x, y, ww, WM_TITLE_H);
        for (int j = rad; j < WM_TITLE_H; j++) {
            uint32_t c = ui_mix(tt, tb, ((j - rad) * 255) / (WM_TITLE_H - 1 - rad));
            console_rect(x, y + j, ww, 1, c);
        }
        console_reset_clip();
        console_rect_alpha(x + 1, y + WM_TITLE_H - 1, ww - 2, 1, t->border, 230);
        console_rect_alpha(x + rad, y, ww - 2 * rad, 1, 0xFFFFFF, focused ? 40 : 18);

        int mx = ui_mouse_x(), my = ui_mouse_y();
        draw_control(w, 2, focused, control_at(w, 2, mx, my));
        draw_control(w, 1, focused, control_at(w, 1, mx, my));
        draw_control(w, 0, focused, control_at(w, 0, mx, my));

        int tw = ui_text_w(w->title, 2);
        int tx = x + (ww - tw) / 2;
        if (tx < x + 78) tx = x + 78;
        if (tx + tw > x + ww - 12) tx = x + ww - 12 - tw;
        if (tx + tw > x + 78) ui_text_fit(tx, y + (WM_TITLE_H - 16) / 2, x + ww - 10 - tx, w->title, tfg, 2);

        int cx = x + 1, cy = y + WM_TITLE_H, cw = ww - 2, ch = wh - WM_TITLE_H - 1;
        if (cw > 0 && ch > 0) {
            console_rect(cx, cy, cw, ch, t->content);
            console_set_clip(cx, cy, cw, ch);
            if (w->draw) w->draw(id, cx, cy, cw, ch);
            console_reset_clip();
        }
    } else {
        uint32_t tt = focused ? t->title_top : ui_mix(t->title_top, t->content, 105);
        uint32_t tb = focused ? t->title_bot : ui_mix(t->title_bot, t->content, 105);
        uint32_t tfg = focused ? t->title_fg : t->title_dim;

        /* window body: base fill shaped to the rounded rectangle */
        console_round(x, y, ww, wh, rad, tt);
        /* title bar vertical gradient (rows below the top corner radius) */
        console_set_clip(x, y, ww, WM_TITLE_H);
        for (int j = rad; j < WM_TITLE_H; j++) {
            uint32_t c = ui_mix(tt, tb, ((j - rad) * 255) / (WM_TITLE_H - 1 - rad));
            console_rect(x, y + j, ww, 1, c);
        }
        console_reset_clip();
        /* hairline under the title bar */
        console_rect_alpha(x + 1, y + WM_TITLE_H - 1, ww - 2, 1, t->border, 220);

        /* surface glare behind title text */
        console_rect_alpha(x + rad, y, ww - 2 * rad, 1, 0xFFFFFF, focused ? 22 : 10);

        /* traffic lights */
        int mx = ui_mouse_x(), my = ui_mouse_y();
        draw_control(w, 2, focused, control_at(w, 2, mx, my));
        draw_control(w, 1, focused, control_at(w, 1, mx, my));
        draw_control(w, 0, focused, control_at(w, 0, mx, my));

        /* title */
        int tx = x + 16;
        if (w->icon >= 0) {
            ui_icon(w->icon, x + 16, y + (WM_TITLE_H - 24) / 2, 24);
            tx = x + 48;
        }
        int title_right = ww >= 150 ? x + ww - 102 : x + ww - 10;
        int tmax = title_right - tx - 10;
        if (tmax > 0) ui_text_fit(tx, y + (WM_TITLE_H - 16) / 2, tmax, w->title, tfg, 2);

        /* content area */
        int cx = x + 1, cy = y + WM_TITLE_H, cw = ww - 2, ch = wh - WM_TITLE_H - 1;
        if (cw > 0 && ch > 0) {
            console_rect(cx, cy, cw, ch, t->content);
            console_set_clip(cx, cy, cw, ch);
            if (w->draw) w->draw(id, cx, cy, cw, ch);
            console_reset_clip();
        }
    }

    /* restore rounded bottom corners over whatever the app painted */
    if (ww > 2 * rad && wh > 2 * rad) {
        s = console_draw_surface(); st = console_stride();
        for (int ry = 0; ry < rad; ry++) {
            int py = y + wh - rad + ry;
            if (py < 0 || py >= sh) continue;
            for (int k = 0; k < rad; k++) {
                int cases[2] = { x + k, x + ww - rad + k };
                for (int side = 0; side < 2; side++) {
                    int px = cases[side];
                    if (px < 0 || px >= sw) continue;
                    uint8_t ok = side == 0 ? ok_bl[ry][k] : ok_br[ry][k];
                    if (!ok) continue;
                    int cov = console_round_cov(px, py, x, y, ww, wh, rad);
                    if (cov >= 255) continue;
                    uint32_t under = side == 0 ? snap_bl[ry][k] : snap_br[ry][k];
                    uint32_t *p = &s[(size_t)py * st + px];
                    *p = console_blend(under, *p, cov);
                }
            }
        }
    }

    /* outer border */
    uint32_t bc;
    if (style_mode == WM_STYLE_MACOS)
        bc = focused ? ui_mix(t->dark ? 0x4A5A75 : 0xB9C2D2, t->accent, 30)
                     : (t->dark ? 0x354258 : 0xC7CFDD);
    else
        bc = focused ? ui_mix(t->border_win, t->accent, 60) : t->border_win;
    console_round_border(x, y, ww, wh, rad, 1, bc, 255);
}

/* Returns an opaque key describing which window control the pointer is over,
 * or -1 when no control is hovered. Used by the desktop loop to avoid
 * repainting the whole scene for title-bar pointer motion that changes nothing. */
int wm_control_hover_key(int mx, int my) {
    int best = -1, bz = -1;
    for (int i = 0; i < WM_MAX; i++) {
        if (!wins[i].used || minimized[i]) continue;
        struct win *w = &wins[i];
        if (mx < w->x || my < w->y || mx >= w->x + w->w || my >= w->y + WM_TITLE_H) continue;
        for (int c = 0; c < 3; c++) {
            if (control_at(w, c, mx, my) && w->z > bz) { bz = w->z; best = i * 4 + c; }
        }
    }
    return best;
}

int wm_draw_content(int id) {
    if (id < 0 || id >= WM_MAX || !wins[id].used || minimized[id] || wm_focused() != id)
        return 0;
    struct win *w = &wins[id];
    int x = w->x + 1, y = w->y + WM_TITLE_H, width = w->w - 2, height = w->h - WM_TITLE_H - 1;
    if (width <= 0 || height <= 0) return 0;
    const ui_theme_t *t = ui_theme();
    console_rect(x, y, width, height, t->content);
    console_set_clip(x, y, width, height);
    if (w->draw) w->draw(id, x, y, width, height);
    console_reset_clip();
    return 1;
}

void wm_draw_all(void) {
    int order[WM_MAX], n = 0;
    for (int i = 0; i < WM_MAX; i++) if (wins[i].used) order[n++] = i;
    for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++)
        if (wins[order[j]].z < wins[order[i]].z) { int t = order[i]; order[i] = order[j]; order[j] = t; }
    int focus = wm_focused();
    for (int k = 0; k < n; k++) {
        int id = order[k];
        if (minimized[id]) continue;
        draw_chrome(id, id == focus);
    }
}

void wm_click(int mx, int my, int left) {
    int order[WM_MAX], n = 0;
    for (int i = 0; i < WM_MAX; i++) if (wins[i].used) order[n++] = i;
    for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++)
        if (wins[order[j]].z > wins[order[i]].z) { int t = order[i]; order[i] = order[j]; order[j] = t; }
    for (int k = 0; k < n; k++) {
        int id = order[k];
        if (minimized[id]) continue;
        struct win *w = &wins[id];
        if (mx < w->x || my < w->y || mx >= w->x + w->w || my >= w->y + w->h) continue;
        if (wm_focused() != id) wm_focus(id);
        if (my < w->y + WM_TITLE_H) {
            if (control_at(w, 0, mx, my)) { wm_close(id); return; }
            if (control_at(w, 1, mx, my)) { wm_maximize(id); return; }
            if (control_at(w, 2, mx, my)) { wm_minimize(id); return; }
            uint64_t nowt = pit_ticks();
            if (last_title_win == id && nowt - last_title_click < 35) {
                wm_maximize(id); last_title_win = -1; return;
            }
            last_title_win = id; last_title_click = nowt;
            if (left && !w->maximized) { dragging = id; drag_dx = mx - w->x; drag_dy = my - w->y; }
            return;
        }
        if (w->click) w->click(id, mx - w->x - 1, my - w->y - WM_TITLE_H);
        return;
    }
}

void wm_drag_to(int mx, int my) {
    if (dragging >= 0 && wins[dragging].used) {
        struct win *w = &wins[dragging];
        if (my <= wm_menubar_h() + 2) { wm_maximize(dragging); return; }
        w->x = mx - drag_dx; w->y = my - drag_dy;
        int ax, ay, aw, ah;
        wm_work_area(&ax, &ay, &aw, &ah);
        int maxy = ay + ah - WM_TITLE_H;
        if (maxy < ay) maxy = ay;
        if (w->y < ay) w->y = ay;
        if (w->y > maxy) w->y = maxy;
        if (w->x < ax - (w->w - 80)) w->x = ax - (w->w - 80);
        if (w->x > ax + aw - 80) w->x = ax + aw - 80;
    } else if (dragging < 0 && motion_cb) {
        motion_cb(mx, my);
    }
}
void wm_drag_end(void) { dragging = -1; }
int wm_dragging(void) { return dragging >= 0; }
void wm_key(int key) {
    int id = wm_focused();
    if (id >= 0 && wins[id].used && wins[id].key) wins[id].key(id, key);
}

int wm_is_open(int id) { return (id >= 0 && id < WM_MAX && wins[id].used); }
int wm_is_open_as(int id, const char *title) {
    if (id < 0 || id >= WM_MAX || !wins[id].used) return 0;
    if (!title) return 1;
    return strcmp(wins[id].title, title) == 0;
}

void wm_minimize(int id) { if (id >= 0 && id < WM_MAX && wins[id].used) { minimized[id] = 1; if (dragging == id) dragging = -1; wm_gen++; } }
void wm_restore(int id)  { if (id >= 0 && id < WM_MAX && wins[id].used) { minimized[id] = 0; wm_focus(id); } }
int  wm_is_minimized(int id) { return (id >= 0 && id < WM_MAX) ? minimized[id] : 0; }
int  wm_hit_test(int mx, int my) {
    for (int i = 0; i < WM_MAX; i++) {
        if (!wins[i].used || minimized[i]) continue;
        if (mx >= wins[i].x && my >= wins[i].y &&
            mx < wins[i].x + wins[i].w && my < wins[i].y + wins[i].h) return 1;
    }
    return 0;
}

int wm_is_maximized(int id) { return (id >= 0 && id < WM_MAX) ? wins[id].maximized : 0; }
void wm_maximize(int id) {
    if (id < 0 || id >= WM_MAX || !wins[id].used) return;
    struct win *w = &wins[id];
    if (w->maximized) {
        w->x = w->old_x; w->y = w->old_y; w->w = w->old_w; w->h = w->old_h;
        w->maximized = 0;
    } else {
        int ax, ay, aw, ah;
        wm_work_area(&ax, &ay, &aw, &ah);
        w->old_x = w->x; w->old_y = w->y; w->old_w = w->w; w->old_h = w->h;
        w->x = ax; w->y = ay; w->w = aw; w->h = ah;
        w->maximized = 1;
    }
    dragging = -1;
    wm_focus(id);
    wm_gen++;
}
void wm_unmaximize(int id) {
    if (id < 0 || id >= WM_MAX || !wins[id].used) return;
    struct win *w = &wins[id];
    if (w->maximized) {
        w->x = w->old_x; w->y = w->old_y; w->w = w->old_w; w->h = w->old_h;
        w->maximized = 0;
        wm_gen++;
    }
}

int wm_hit_id(int mx, int my) {
    int best = -1, bz = -1;
    for (int i = 0; i < WM_MAX; i++) {
        if (!wins[i].used || minimized[i]) continue;
        if (mx >= wins[i].x && my >= wins[i].y &&
            mx < wins[i].x + wins[i].w && my < wins[i].y + wins[i].h) {
            if (wins[i].z > bz) { bz = wins[i].z; best = i; }
        }
    }
    return best;
}
