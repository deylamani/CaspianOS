#include <stdint.h>
#include "clockwin.h"
#include "ui.h"
#include "wm.h"
#include "console.h"
#include "kstring.h"
#include "setwin.h"

static int clk_id = -1;
static int ch, cm, cs;
static int editing;

static void load_rtc(void) {
    char b[9]; console_read_clock(b);
    ch = (b[0] - '0') * 10 + (b[1] - '0');
    cm = (b[3] - '0') * 10 + (b[4] - '0');
    cs = (b[6] - '0') * 10 + (b[7] - '0');
}
static void pad2(char *o, int v) { o[0] = (char)('0' + v / 10); o[1] = (char)('0' + v % 10); }
static void fmt_time(char *o, int h, int m, int s) {
    pad2(o, h); o[2] = ':'; pad2(o + 3, m); o[5] = ':'; pad2(o + 6, s); o[8] = 0;
}
static void local_time(int *h, int *m) {
    int total = ch * 60 + cm + tz_minutes_offset;
    while (total < 0) total += 24 * 60;
    while (total >= 24 * 60) total -= 24 * 60;
    *h = total / 60;
    *m = total % 60;
}
static void fmt_local(char *o) {
    int h, m; local_time(&h, &m);
    fmt_time(o, h, m, cs);
}

static void clock_icon_btn(int x, int y, int w, int h, const char *label, int style) {
    ui_button(x, y, w, h, label, style, ui_hover(x, y, w, h));
}

static void draw_analog(int cx, int cy, int r) {
    const ui_theme_t *t = ui_theme();
    console_circle(cx, cy, r + 4, ui_mix(t->well, t->content, 80));
    console_ring(cx, cy, r, 3, t->border2);
    console_ring_alpha(cx, cy, r - 1, 1, t->accent, 60);
    for (int i = 0; i < 12; i++) {
        int a = i * 1024 / 12;
        int sx = ui_sin(a), sy = -ui_cos(a);
        int rr = r - 9;
        int px = cx + (sx * rr) / 256, py = cy + (sy * rr) / 256;
        if (i % 3 == 0) console_circle(px, py, 2, t->accent_hi);
        else console_circle(px, py, 1, t->text_mute);
    }
    int lh, lm; local_time(&lh, &lm);
    int ah = (lh % 12) * 1024 / 12 + (lm * 1024) / 720;
    int am = lm * 1024 / 60 + (cs * 1024) / 3600;
    int as = cs * 1024 / 60;
    int hx = cx + (ui_sin(ah) * (r * 46 / 100)) / 256;
    int hy = cy - (ui_cos(ah) * (r * 46 / 100)) / 256;
    int mx = cx + (ui_sin(am) * (r * 70 / 100)) / 256;
    int my = cy - (ui_cos(am) * (r * 70 / 100)) / 256;
    int sx = cx + (ui_sin(as) * (r * 78 / 100)) / 256;
    int sy = cy - (ui_cos(as) * (r * 78 / 100)) / 256;
    console_line_alpha(cx, cy, hx, hy, 4, t->text, 255);
    console_line_alpha(cx, cy, mx, my, 2, t->text_dim, 255);
    console_line_alpha(cx, cy, sx, sy, 1, t->accent, 255);
    console_circle(cx, cy, 4, t->accent);
    console_circle(cx, cy, 2, t->well);
}

static void clk_draw(int id, int x, int y, int w, int h) {
    (void)id; (void)h;
    const ui_theme_t *t = ui_theme();

    /* live RTC while not editing */
    if (!editing) load_rtc();

    /* header panel */
    int hx = x + 14, hy = y + 12, hw = w - 28, hh = 122;
    ui_inset(hx, hy, hw, hh, 14, 0);
    draw_analog(hx + 60, hy + 61, 44);

    int dx = hx + 118, dy = hy + 16;
    char loc[9]; fmt_local(loc);
    ui_text(dx, dy, loc, editing ? t->warn : t->text, 3);
    char date[16]; ui_date_short(date);
    char tzb[12]; ui_timezone_str(tzb);
    ui_text(dx + 2, hy + 52, date, t->text_dim, 1);
    ui_text(dx + 2, hy + 68, tzb, t->accent_hi, 1);
    ui_text(dx + 2, hy + 88, editing ? "Adjusted - press Set" : "Live RTC", t->text_mute, 1);

    /* status chip */
    int chip_w = 62, chip_x = hx + hw - chip_w - 12, chip_y = hy + 14;
    console_round(chip_x, chip_y, chip_w, 20, 10, editing ? t->warn_soft : t->success_soft);
    console_round_border(chip_x, chip_y, chip_w, 20, 10, 1, editing ? t->warn : t->success, 120);
    ui_text_c(chip_x + chip_w / 2, chip_y + 6, editing ? "EDIT" : "LIVE", editing ? t->warn : t->success_text, 1);

    /* row 1: adjust hour / minute */
    int bx = x + 18, bw = 84, bh = 34, gap = 8;
    int r1y = y + 146;
    clock_icon_btn(bx, r1y, bw, bh, "-H", UI_BTN_NORMAL);
    clock_icon_btn(bx + (bw + gap), r1y, bw, bh, "+H", UI_BTN_NORMAL);
    clock_icon_btn(bx + 2 * (bw + gap), r1y, bw, bh, "-M", UI_BTN_NORMAL);
    clock_icon_btn(bx + 3 * (bw + gap), r1y, bw, bh, "+M", UI_BTN_NORMAL);

    /* row 2: seconds + actions */
    int r2y = y + 188;
    clock_icon_btn(bx, r2y, bw, bh, "-S", UI_BTN_NORMAL);
    clock_icon_btn(bx + bw + gap, r2y, bw, bh, "+S", UI_BTN_NORMAL);
    clock_icon_btn(bx + 2 * (bw + gap) + 6, r2y, 88, bh, "Set", UI_BTN_PRIMARY);
    clock_icon_btn(bx + 2 * (bw + gap) + 6 + 96, r2y, 88, bh, "Sync", UI_BTN_NORMAL);

    ui_text(x + 20, y + 238, "Keys: h/H hour  m/M minute  s set  r sync", t->text_mute, 1);
    ui_text(x + 20, y + 254, "Time is read from the CMOS real-time clock.", t->text_mute, 1);

    /* small accent underline */
    int val_y = y + 238 + 22;
    (void)val_y;
}

static void clk_adjust(int what, int delta) {
    if (!editing) { load_rtc(); editing = 1; }
    if (what == 0) { ch = (ch + delta + 24) % 24; }
    else if (what == 1) { cm = (cm + delta + 60) % 60; }
    else { cs = (cs + delta + 60) % 60; }
}

static void clk_apply(void) {
    console_set_clock(ch, cm, cs);
    editing = 0;
}

static void clk_click(int id, int lx, int ly) {
    (void)id;
    int bx = 18, bw = 84, bh = 34, gap = 8;
    if (ly >= 146 && ly < 146 + bh) {
        if (lx >= bx && lx < bx + bw) { clk_adjust(0, -1); return; }
        if (lx >= bx + bw + gap && lx < bx + 2 * (bw + gap)) { clk_adjust(0, 1); return; }
        if (lx >= bx + 2 * (bw + gap) && lx < bx + 3 * (bw + gap)) { clk_adjust(1, -1); return; }
        if (lx >= bx + 3 * (bw + gap) && lx < bx + 4 * (bw + gap)) { clk_adjust(1, 1); return; }
    }
    if (ly >= 188 && ly < 188 + bh) {
        if (lx >= bx && lx < bx + bw) { clk_adjust(2, -1); return; }
        if (lx >= bx + bw + gap && lx < bx + 2 * (bw + gap)) { clk_adjust(2, 1); return; }
        int setx = bx + 2 * (bw + gap) + 6;
        if (lx >= setx && lx < setx + 88) { clk_apply(); return; }
        if (lx >= setx + 96 && lx < setx + 96 + 88) { load_rtc(); editing = 0; return; }
    }
}

static void clk_key(int id, int k) {
    (void)id;
    if (k == 'h') clk_adjust(0, -1);
    else if (k == 'H') clk_adjust(0, 1);
    else if (k == 'm') clk_adjust(1, -1);
    else if (k == 'M') clk_adjust(1, 1);
    else if (k == 's') { if (!editing) load_rtc(); clk_apply(); }
    else if (k == 'r') { load_rtc(); editing = 0; }
    else if (k == '\n') { if (!editing) load_rtc(); clk_apply(); }
    else if (k == 27) { load_rtc(); editing = 0; }
}

int clockwin_open(void) {
    if (clk_id >= 0 && wm_is_open_as(clk_id, "Clock")) { wm_focus(clk_id); return clk_id; }
    clk_id = -1;
    load_rtc();
    editing = 0;
    clk_id = wm_open("Clock", 380, 96, 400, 322, clk_draw, clk_key, clk_click);
    wm_set_icon(clk_id, UI_ICON_CLOCK);
    return clk_id;
}
