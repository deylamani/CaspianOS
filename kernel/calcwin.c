#include <stdint.h>
#include "calcwin.h"
#include "ui.h"
#include "wm.h"
#include "console.h"
#include "kstring.h"

static long long acc, cur;
static int op, fresh;
static int calc_id = -1;

static long long apply_op(long long a, long long b, int o) {
    if (o == 1) return a + b;
    if (o == 2) return a - b;
    if (o == 3) return a * b;
    if (o == 4) return b ? a / b : 0;
    return b;
}
static void itoa_ll(long long v, char *out) {
    if (v == 0) { out[0] = '0'; out[1] = 0; return; }
    char tmp[24]; int n = 0;
    int neg = v < 0;
    unsigned long long u = neg ? (unsigned long long)(-v) : (unsigned long long)v;
    while (u) { tmp[n++] = (char)('0' + (u % 10)); u /= 10; }
    int p = 0;
    if (neg) out[p++] = '-';
    while (n) out[p++] = tmp[--n];
    out[p] = 0;
}
static void on_digit(int d) {
    if (fresh) { cur = 0; fresh = 0; }
    if (cur > 99999999) return;
    cur = cur * 10 + d;
}
static void on_op(int o) {
    if (!fresh) { acc = apply_op(acc, cur, op); cur = acc; }
    op = o; fresh = 1;
}
static void on_eq(void) {
    if (!fresh) { acc = apply_op(acc, cur, op); cur = acc; }
    op = 0; fresh = 1;
}
static void on_clear(void) { acc = 0; cur = 0; op = 0; fresh = 1; }

static const char *labels[16] = { "7","8","9","/","4","5","6","*","1","2","3","-","0","C","=","+" };

struct calc_geom { int dx, dy, dw, dh, kx, ky, kw, kh, gap; };
static void calc_geom(int w, int h, struct calc_geom *g) {
    g->dx = 12; g->dy = 12; g->dw = w - 24; g->dh = 72;
    g->kx = 13; g->ky = 96; g->gap = 8;
    g->kw = (w - 2 * g->kx - 3 * g->gap) / 4;
    int availh = h - g->ky - 13;
    g->kh = (availh - 3 * g->gap) / 4;
    if (g->kh < 36) g->kh = 36;
    if (g->kw < 30) g->kw = 30;
}

static void calc_draw(int id, int x, int y, int w, int h) {
    (void)id;
    const ui_theme_t *t = ui_theme();
    struct calc_geom g; calc_geom(w, h, &g);

    /* display */
    int dx = x + g.dx, dy = y + g.dy, dw = g.dw, dh = g.dh;
    console_shadow(dx, dy, dw, dh, 14, 2, 6, t->dark ? 70 : 35);
    ui_inset(dx, dy, dw, dh, 14, 0);
    console_rect_alpha(dx + 14, dy + 1, dw - 28, 1, 0x000000, t->dark ? 90 : 20);

    if (op) {
        char expr[32]; int p = ui_itoa(acc, expr);
        expr[p++] = ' ';
        expr[p++] = op == 1 ? '+' : op == 2 ? '-' : op == 3 ? '*' : '/';
        expr[p] = 0;
        ui_text(dx + 14, dy + 10, expr, t->text_mute, 1);
    } else {
        ui_text(dx + 14, dy + 10, "CASPIAN CALC", t->text_mute, 1);
    }

    char buf[24]; itoa_ll(cur, buf);
    int len = 0; while (buf[len]) len++;
    int sc = 4;
    if (len > 7) sc = 3;
    if (len > 10) sc = 2;
    int tw = len * 8 * sc;
    if (tw > dw - 28) { sc = 2; tw = len * 16; }
    if (tw > dw - 28) { ui_text_fit_r(dx + dw - 14, dy + 36, dw - 28, buf, t->text, 2); }
    else {
        int ty = dy + dh - 12 - 8 * sc;
        ui_text_r(dx + dw - 14, ty, buf, t->text, sc);
    }

    /* keys */
    for (int i = 0; i < 16; i++) {
        int gx = i & 3, gy = i >> 2;
        int bx = x + g.kx + gx * (g.kw + g.gap);
        int by = y + g.ky + gy * (g.kh + g.gap);
        const char *lbl = labels[i];
        int hov = ui_hover(bx, by, g.kw, g.kh);
        int style = UI_BTN_NORMAL;
        char c = lbl[0];
        if (c == '=') style = UI_BTN_PRIMARY;
        else if (c == 'C') style = UI_BTN_DANGER;
        else if (c == '/' || c == '*' || c == '-' || c == '+') style = UI_BTN_SOFT;
        ui_button(bx, by, g.kw, g.kh, lbl, style, hov);
    }
}

static void calc_click(int id, int lx, int ly) {
    int wx, wy, ww, wh;
    if (!wm_rect(id, &wx, &wy, &ww, &wh)) return;
    (void)wx; (void)wy;
    struct calc_geom g; calc_geom(ww - 2, wh - WM_TITLE_H - 1, &g);
    int rx = lx - g.kx, ry = ly - g.ky;
    if (rx < 0 || ry < 0) return;
    int gx = rx / (g.kw + g.gap), gy = ry / (g.kh + g.gap);
    if (gx < 0 || gx > 3 || gy < 0 || gy > 3) return;
    if (rx - gx * (g.kw + g.gap) >= g.kw) return;
    if (ry - gy * (g.kh + g.gap) >= g.kh) return;
    int i = gy * 4 + gx;
    char c = labels[i][0];
    if (c >= '0' && c <= '9') on_digit(c - '0');
    else if (c == '+') on_op(1);
    else if (c == '-') on_op(2);
    else if (c == '*') on_op(3);
    else if (c == '/') on_op(4);
    else if (c == '=') on_eq();
    else if (c == 'C') on_clear();
}
static void calc_key(int id, int k) {
    (void)id;
    if (k >= '0' && k <= '9') on_digit(k - '0');
    else if (k == '+') on_op(1);
    else if (k == '-') on_op(2);
    else if (k == '*') on_op(3);
    else if (k == '/') on_op(4);
    else if (k == '=' || k == '\n') on_eq();
    else if (k == 'c' || k == 'C') on_clear();
}

int calcwin_open(void) {
    if (calc_id >= 0 && wm_is_open_as(calc_id, "Calculator")) { wm_focus(calc_id); return calc_id; }
    calc_id = -1;
    on_clear();
    calc_id = wm_open("Calculator", 250, 74, 300, 410, calc_draw, calc_key, calc_click);
    wm_set_icon(calc_id, UI_ICON_CALC);
    return calc_id;
}
