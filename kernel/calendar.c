#include <stdint.h>
#include "calendar.h"
#include "ui.h"
#include "wm.h"
#include "console.h"
#include "kstring.h"
#include "keyboard.h"

static int cal_id = -1;
static int view_y, view_m;
static int sel_y, sel_m, sel_d;

static const char *const day_short[7] = { "Su", "Mo", "Tu", "We", "Th", "Fr", "Sa" };
static const char *const day_abb[7] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
static const char *const mon_names[12] = {
    "January", "February", "March", "April", "May", "June",
    "July", "August", "September", "October", "November", "December"
};

static int is_leap(int y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; }
static int dim(int y, int m) {
    static const int d[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    if (m == 2 && is_leap(y)) return 29;
    return d[m - 1];
}
static int dow(int y, int m, int d) {
    static const int t[12] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
    if (m < 3) y -= 1;
    int w = (y + y / 4 - y / 100 + y / 400 + t[m - 1] + d) % 7;
    if (w < 0) w += 7;
    return w;
}
static int day_of_year(int y, int m, int d) {
    int n = d;
    for (int i = 1; i < m; i++) n += dim(y, i);
    return n;
}
static void read_today(int *y, int *m, int *d) {
    ui_date_local(y, m, d);
}

static void set_month(int y, int m) {
    while (m < 1) { m += 12; y--; }
    while (m > 12) { m -= 12; y++; }
    int lim = dim(y, m);
    if (sel_d > lim) sel_d = lim;
    if (sel_d < 1) sel_d = 1;
    view_y = sel_y = y; view_m = sel_m = m;
}

typedef struct { int gx, gy, cw, ch, x0; } cal_geom_t;
static void cal_geom(int w, cal_geom_t *g) {
    int gw = w - 28;
    g->cw = gw / 7;
    g->x0 = 14 + (gw - g->cw * 7) / 2;
    g->gy = 78;
    g->ch = 38;
    g->gx = 0;
}

static void cal_draw(int id, int x, int y, int w, int h) {
    (void)id; (void)h;
    const ui_theme_t *t = ui_theme();
    int ty, tm_, td;
    read_today(&ty, &tm_, &td);

    /* header */
    ui_button(x + 14, y + 12, 36, 30, "<", UI_BTN_NORMAL, ui_hover(x + 14, y + 12, 36, 30));
    ui_button(x + 54, y + 12, 36, 30, ">", UI_BTN_NORMAL, ui_hover(x + 54, y + 12, 36, 30));
    ui_button(x + w - 14 - 78, y + 12, 78, 30, "Today", UI_BTN_SOFT,
              ui_hover(x + w - 14 - 78, y + 12, 78, 30));
    char title[32]; int p = 0;
    const char *mn = mon_names[view_m - 1];
    while (*mn) title[p++] = *mn++;
    title[p++] = ' ';
    int yy = view_y;
    title[p++] = (char)('0' + (yy / 1000) % 10);
    title[p++] = (char)('0' + (yy / 100) % 10);
    title[p++] = (char)('0' + (yy / 10) % 10);
    title[p++] = (char)('0' + yy % 10);
    title[p] = 0;
    ui_text_c(x + w / 2, y + 20, title, t->text, 2);

    cal_geom_t g; cal_geom(w, &g);

    /* weekday labels */
    for (int c = 0; c < 7; c++) {
        int cx = x + g.x0 + c * g.cw + g.cw / 2;
        int wd = (c + 6) % 7;
        ui_text_c(cx, y + 56, day_short[wd], t->text_mute, 1);
    }

    int first = dow(view_y, view_m, 1);
    int total = dim(view_y, view_m);
    int cells = first + total;
    if (cells > 42) cells = 42;

    for (int i = 0; i < cells; i++) {
        int col = i % 7, row = i / 7;
        int day = i - first + 1;
        if (day < 1 || day > total) continue;
        int cx = x + g.x0 + col * g.cw;
        int cy = y + g.gy + row * g.ch;
        int hov = ui_hover(cx + 3, cy + 3, g.cw - 6, g.ch - 6);
        int is_today = (view_y == ty && view_m == tm_ && day == td);
        int is_sel = (view_y == sel_y && view_m == sel_m && day == sel_d);
        if (is_today) {
            console_round(cx + 5, cy + 4, g.cw - 10, g.ch - 8, 10, t->accent);
        } else if (is_sel) {
            console_round(cx + 5, cy + 4, g.cw - 10, g.ch - 8, 10, t->accent_soft2);
            console_round_border(cx + 5, cy + 4, g.cw - 10, g.ch - 8, 10, 1, t->accent, 170);
        } else if (hov) {
            console_round(cx + 5, cy + 4, g.cw - 10, g.ch - 8, 10, t->surface2);
        }
        char nb[8]; int q = ui_itoa(day, nb);
        (void)q;
        uint32_t fg = is_today ? t->on_accent : (is_sel ? t->text : (hov ? t->text : t->text_dim));
        ui_text_c(cx + g.cw / 2, cy + (g.ch - 16) / 2, nb, fg, 2);
    }

    /* selected day summary */
    int wy = dow(sel_y, sel_m, sel_d);
    char info[64]; int q = 0;
    const char *dn = day_abb[wy]; while (*dn) info[q++] = *dn++;
    info[q++] = ','; info[q++] = ' ';
    int p2 = ui_itoa(sel_d, info + q); q += p2;
    info[q++] = ' ';
    const char *sm = mon_names[sel_m - 1]; while (*sm) info[q++] = *sm++;
    info[q++] = ' ';
    int sy = sel_y;
    char yb[8]; int yp = 0;
    yb[yp++] = (char)('0' + (sy / 1000) % 10);
    yb[yp++] = (char)('0' + (sy / 100) % 10);
    yb[yp++] = (char)('0' + (sy / 10) % 10);
    yb[yp++] = (char)('0' + sy % 10);
    yb[yp] = 0;
    for (int i = 0; i < yp; i++) info[q++] = yb[i];
    info[q] = 0;
    ui_text_fit_c(x + w / 2, y + 322, w - 30, info, t->text, 2);

    char sub[64]; int sp = 0;
    const char *s1 = "Day "; while (*s1) sub[sp++] = *s1++;
    sp += ui_itoa(day_of_year(sel_y, sel_m, sel_d), sub + sp);
    const char *s2 = " of "; while (*s2) sub[sp++] = *s2++;
    sp += ui_itoa(is_leap(sel_y) ? 366 : 365, sub + sp);
    const char *s3 = "  |  Today: "; while (*s3) sub[sp++] = *s3++;
    sp += ui_itoa(td, sub + sp);
    sub[sp++] = ' ';
    const char *s4 = mon_names[tm_ - 1]; while (*s4) sub[sp++] = *s4++;
    sub[sp] = 0;
    ui_text_fit_c(x + w / 2, y + 352, w - 30, sub, t->text_mute, 1);
    ui_text_c(x + w / 2, y + 372, "Use < > to browse months  |  click a day", t->text_mute, 1);
}

static void cal_click(int id, int lx, int ly) {
    int wx, wy, ww, wh;
    if (!wm_rect(id, &wx, &wy, &ww, &wh)) return;
    int w = ww - 2;
    if (ly >= 12 && ly < 42) {
        if (lx >= 14 && lx < 50) { set_month(view_y, view_m - 1); return; }
        if (lx >= 54 && lx < 90) { set_month(view_y, view_m + 1); return; }
        if (lx >= w - 14 - 78 && lx < w - 14) {
            int ty, tm_, td; read_today(&ty, &tm_, &td);
            set_month(ty, tm_);
            sel_y = ty; sel_m = tm_; sel_d = td;
            return;
        }
    }
    cal_geom_t g; cal_geom(w, &g);
    if (ly < g.gy || ly >= g.gy + 6 * g.ch) return;
    if (lx < g.x0 || lx >= g.x0 + 7 * g.cw) return;
    int col = (lx - g.x0) / g.cw;
    int row = (ly - g.gy) / g.ch;
    if (col < 0 || col > 6 || row < 0 || row > 5) return;
    int day = row * 7 + col - dow(view_y, view_m, 1) + 1;
    if (day < 1 || day > dim(view_y, view_m)) return;
    sel_y = view_y; sel_m = view_m; sel_d = day;
}

static void cal_key(int id, int k) {
    (void)id;
    if (k == KEY_LEFT) set_month(view_y, view_m - 1);
    else if (k == KEY_RIGHT) set_month(view_y, view_m + 1);
    else if (k == 't' || k == 'T') {
        int ty, tm_, td; read_today(&ty, &tm_, &td);
        set_month(ty, tm_);
        sel_y = ty; sel_m = tm_; sel_d = td;
    }
}

int calendar_open(void) {
    if (cal_id >= 0 && wm_is_open_as(cal_id, "Calendar")) { wm_focus(cal_id); return cal_id; }
    cal_id = -1;
    int ty, tm_, td; read_today(&ty, &tm_, &td);
    set_month(ty, tm_);
    sel_y = ty; sel_m = tm_; sel_d = td;
    cal_id = wm_open("Calendar", 440, 130, 436, 436, cal_draw, cal_key, cal_click);
    wm_set_icon(cal_id, UI_ICON_CALENDAR);
    return cal_id;
}
