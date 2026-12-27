#include <stdint.h>
#include <stddef.h>
#include "ui.h"
#include "console.h"
#include "wm.h"
#include "setwin.h"
#include "kstring.h"

/* ================================================================== */
/* Theme                                                               */
/* ================================================================== */

uint32_t ui_mix(uint32_t a, uint32_t b, int t) {
    if (t <= 0) return a & 0xFFFFFF;
    if (t >= 255) return b & 0xFFFFFF;
    int ar = (a >> 16) & 255, ag = (a >> 8) & 255, ab = a & 255;
    int br = (b >> 16) & 255, bg = (b >> 8) & 255, bb = b & 255;
    int r = ar + ((br - ar) * t) / 255;
    int g = ag + ((bg - ag) * t) / 255;
    int bl = ab + ((bb - ab) * t) / 255;
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)bl;
}

int ui_lum(uint32_t c) {
    int r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255;
    return (r * 77 + g * 150 + b * 29) >> 8;
}

static ui_theme_t th;
static int th_ready, th_dark, th_style;
static uint32_t th_accent;

const ui_theme_t *ui_theme(void) {
    uint32_t bg = 0, panel = 0, fg = 0, accent = 0x3DA5F4;
    wm_get_theme(&bg, &panel, &fg, &accent);
    (void)panel; (void)fg;
    int dark = ui_lum(bg) < 128;
    int style = wm_style();
    if (th_ready && dark == th_dark && accent == th_accent && style == th_style) return &th;
    th_ready = 1; th_dark = dark; th_accent = accent; th_style = style; th.dark = dark;
    th.accent = accent;
    if (dark) {
        th.content = 0x0E1626;
        th.content2 = 0x121D31;
        th.surface = 0x16223A;
        th.surface_lo = 0x121C30;
        th.surface2 = 0x1E2D47;
        th.surface3 = 0x2A3C5C;
        th.well = 0x0A1220;
        th.border = 0x24344F;
        th.border2 = 0x31476A;
        th.text = 0xE8F0FA;
        th.text_dim = 0xA3B5CE;
        th.text_mute = 0x6C82A0;
        th.accent_hi = ui_mix(accent, 0xFFFFFF, 70);
        th.accent_lo = ui_mix(accent, 0x050912, 86);
        th.accent_soft = ui_mix(th.content, accent, 58);
        th.accent_soft2 = ui_mix(th.content, accent, 104);
        th.on_accent = ui_lum(accent) > 168 ? 0x0B1220 : 0xFFFFFF;
        th.danger = 0xFF5F57;
        th.danger_hi = ui_mix(0xFF5F57, 0xFFFFFF, 46);
        th.danger_soft = ui_mix(th.content, 0xFF5F57, 54);
        th.danger_text = ui_mix(0xFF8A84, 0xFFFFFF, 20);
        th.success = 0x4CD97B;
        th.success_soft = ui_mix(th.content, 0x4CD97B, 50);
        th.success_text = 0x7BEBA4;
        th.warn = 0xF5B93D;
        th.warn_soft = ui_mix(th.content, 0xF5B93D, 50);
        th.title_top = 0x1C2B47;
        th.title_bot = 0x15223A;
        th.title_fg = 0xEAF2FC;
        th.title_dim = 0x9FB2CC;
        th.border_win = 0x3D567C;
        th.menu = 0x101B2E;
        th.menu_border = 0x2C3F60;
    } else {
        th.content = 0xF2F5FA;
        th.content2 = 0xE8EDF6;
        th.surface = 0xFFFFFF;
        th.surface_lo = 0xF6F8FC;
        th.surface2 = 0xE6EBF5;
        th.surface3 = 0xD6DEEB;
        th.well = 0xEDF1F8;
        th.border = 0xDCE2EE;
        th.border2 = 0xC3CEE0;
        th.text = 0x15213A;
        th.text_dim = 0x4C5D78;
        th.text_mute = 0x7D8CA5;
        th.accent_hi = ui_mix(accent, 0x0A1424, 50);
        th.accent_lo = ui_mix(accent, 0x0A1424, 62);
        th.accent_soft = ui_mix(th.content, accent, 46);
        th.accent_soft2 = ui_mix(th.content, accent, 88);
        th.on_accent = ui_lum(accent) > 168 ? 0x0B1220 : 0xFFFFFF;
        th.danger = 0xE5484D;
        th.danger_hi = ui_mix(0xE5484D, 0x0A1424, 24);
        th.danger_soft = ui_mix(th.content, 0xE5484D, 46);
        th.danger_text = 0xC92A30;
        th.success = 0x2F9E5B;
        th.success_soft = ui_mix(th.content, 0x2F9E5B, 46);
        th.success_text = 0x1E7A45;
        th.warn = 0xD99A1E;
        th.warn_soft = ui_mix(th.content, 0xD99A1E, 46);
        th.title_top = 0xFDFDFE;
        th.title_bot = 0xE8EDF6;
        th.title_fg = 0x15213A;
        th.title_dim = 0x5B6B86;
        th.border_win = 0xC4CFE2;
        th.menu = 0xFAFBFE;
        th.menu_border = 0xCDD7E8;
    }
    if (style == WM_STYLE_MACOS) {
        if (dark) {
            th.content = 0x1E1F22;
            th.content2 = 0x26272B;
            th.surface = 0x2A2B30;
            th.surface_lo = 0x242529;
            th.surface2 = 0x383A40;
            th.surface3 = 0x484A52;
            th.well = 0x16171A;
            th.border = 0x3A3C43;
            th.border2 = 0x4A4D56;
            th.text = 0xF5F5F7;
            th.text_dim = 0xB8BCC6;
            th.text_mute = 0x858A96;
            th.title_top = 0x2A3344;
            th.title_bot = 0x232C3B;
            th.title_fg = 0xF2F6FF;
            th.title_dim = 0x9AA3B2;
            th.border_win = 0x3A465B;
            th.menu = 0x24262B;
            th.menu_border = 0x42454D;
        } else {
            th.content = 0xF5F5F7;
            th.content2 = 0xECECF0;
            th.surface = 0xFFFFFF;
            th.surface_lo = 0xFAFAFC;
            th.surface2 = 0xE6E6EC;
            th.surface3 = 0xD6D6DE;
            th.well = 0xFFFFFF;
            th.border = 0xD9D9E0;
            th.border2 = 0xC4C5CF;
            th.text = 0x1D1D1F;
            th.text_dim = 0x55555C;
            th.text_mute = 0x86868B;
            th.title_top = 0xF7F8FB;
            th.title_bot = 0xECEFF4;
            th.title_fg = 0x1B2230;
            th.title_dim = 0x7C8494;
            th.border_win = 0xC2C7D1;
            th.menu = 0xF5F5F7;
            th.menu_border = 0xC9C9D2;
        }
        th.accent_soft = ui_mix(th.content, accent, 64);
        th.accent_soft2 = ui_mix(th.content, accent, 118);
    } else if (style == WM_STYLE_WIN10) {
        if (dark) {
            th.content = 0x202020;
            th.content2 = 0x181818;
            th.surface = 0x2B2B2B;
            th.surface_lo = 0x262626;
            th.surface2 = 0x333333;
            th.surface3 = 0x3D3D3D;
            th.well = 0x171717;
            th.border = 0x3A3A3A;
            th.border2 = 0x4A4A4A;
            th.text = 0xFFFFFF;
            th.text_dim = 0xC8C8C8;
            th.text_mute = 0x909090;
            th.title_top = 0x2B2B2B;
            th.title_bot = 0x2B2B2B;
            th.title_fg = 0xFFFFFF;
            th.title_dim = 0xA8A8A8;
            th.border_win = 0x3D3D3D;
            th.menu = 0x202020;
            th.menu_border = 0x3D3D3D;
        } else {
            th.content = 0xF3F3F3;
            th.content2 = 0xE9E9E9;
            th.surface = 0xFFFFFF;
            th.surface_lo = 0xFBFBFB;
            th.surface2 = 0xE4E4E4;
            th.surface3 = 0xD5D5D5;
            th.well = 0xFFFFFF;
            th.border = 0xD6D6D6;
            th.border2 = 0xBEBEBE;
            th.text = 0x1A1A1A;
            th.text_dim = 0x5A5A5A;
            th.text_mute = 0x858585;
            th.title_top = 0xFFFFFF;
            th.title_bot = 0xFFFFFF;
            th.title_fg = 0x1A1A1A;
            th.title_dim = 0x6E6E6E;
            th.border_win = 0xB4B4B4;
            th.menu = 0xF2F2F2;
            th.menu_border = 0xBEBEBE;
        }
        th.accent_soft = ui_mix(th.content, accent, 60);
        th.accent_soft2 = ui_mix(th.content, accent, 110);
    }
    return &th;
}

/* ================================================================== */
/* Pointer / hover                                                     */
/* ================================================================== */

static int g_mx = -1, g_my = -1;
void ui_set_mouse(int x, int y) { g_mx = x; g_my = y; }
int ui_mouse_x(void) { return g_mx; }
int ui_mouse_y(void) { return g_my; }
int ui_hover(int x, int y, int w, int h) {
    return g_mx >= x && g_mx < x + w && g_my >= y && g_my < y + h;
}

static const char *const cursor_bmp[19] = {
    "O...........",
    "OO..........",
    "OWO.........",
    "OWWO........",
    "OWWWO.......",
    "OWWWWO......",
    "OWWWWWO.....",
    "OWWWWWWO....",
    "OWWWWWWWO...",
    "OWWWWWWWWO..",
    "OWWWWWWWWWO.",
    "OWWWWWWWWWWO",
    "OWWWWWWWOOO.",
    "OWWWWWWWO...",
    "OWWWOWWWO...",
    "OWWO.OWWO...",
    "OWO...OWWO..",
    "OO.....OWWO.",
    "O.......OOO.",
};

#define CURSOR_W 13
#define CURSOR_H 20
static uint32_t cursor_bg[CURSOR_H][CURSOR_W];
static int cursor_bg_valid, cursor_bg_x, cursor_bg_y;

void ui_cursor_invalidate(void) { cursor_bg_valid = 0; }

static void cursor_capture(int mx, int my) {
    uint32_t *surface = console_draw_surface();
    int stride = console_stride(), width = console_width(), height = console_height();
    for (int y = 0; y < CURSOR_H; y++) {
        for (int x = 0; x < CURSOR_W; x++) {
            int px = mx + x, py = my + y;
            cursor_bg[y][x] = (px >= 0 && px < width && py >= 0 && py < height)
                ? surface[(size_t)py * stride + px] : 0;
        }
    }
    cursor_bg_x = mx;
    cursor_bg_y = my;
    cursor_bg_valid = 1;
}

static void cursor_restore(void) {
    if (!cursor_bg_valid) return;
    uint32_t *surface = console_draw_surface();
    int stride = console_stride(), width = console_width(), height = console_height();
    for (int y = 0; y < CURSOR_H; y++) {
        int py = cursor_bg_y + y;
        if (py < 0 || py >= height) continue;
        for (int x = 0; x < CURSOR_W; x++) {
            int px = cursor_bg_x + x;
            if (px >= 0 && px < width)
                surface[(size_t)py * stride + px] = cursor_bg[y][x];
        }
    }
}

static void cursor_paint(int mx, int my) {
    uint32_t *s = console_draw_surface();
    int st = console_stride(), sw = console_width(), sh = console_height();
    /* Soft drop shadow under the white body, then crisp 1px outline/fill. */
    for (int y = 0; y < 19; y++) {
        const char *row = cursor_bmp[y];
        int py = my + y + 1;
        if (py < 0 || py >= sh) continue;
        uint32_t *line = s + (size_t)py * st;
        for (int x = 0; x < 12; x++) {
            if (row[x] != 'W') continue;
            int px = mx + x + 1;
            if (px >= 0 && px < sw) line[px] = console_blend(line[px], 0x000000, 70);
        }
    }
    for (int y = 0; y < 19; y++) {
        const char *row = cursor_bmp[y];
        int py = my + y;
        if (py < 0 || py >= sh) continue;
        uint32_t *line = s + (size_t)py * st;
        for (int x = 0; x < 12; x++) {
            char c = row[x];
            if (c != 'O' && c != 'W') continue;
            int px = mx + x;
            if (px < 0 || px >= sw) continue;
            line[px] = (c == 'O') ? 0x0B111C : 0xFDFEFF;
        }
    }
}

void ui_draw_cursor(int mx, int my) {
    console_reset_clip();
    cursor_capture(mx, my);
    cursor_paint(mx, my);
}

int ui_cursor_saved(int *x, int *y) {
    if (!cursor_bg_valid) return 0;
    if (x) *x = cursor_bg_x;
    if (y) *y = cursor_bg_y;
    return 1;
}

/* Put the saved background back without forgetting where the cursor was;
 * used before partial scene repaints so old cursor pixels never linger. */
void ui_cursor_restore(void) {
    console_reset_clip();
    cursor_restore();
}

void ui_cursor_move(int mx, int my) {
    console_rect_t updated[2];
    if (!cursor_bg_valid) {
        ui_draw_cursor(mx, my);
        updated[0] = (console_rect_t){ mx, my, CURSOR_W, CURSOR_H };
        console_present_batch(updated, 1);
        return;
    }
    int old_x = cursor_bg_x, old_y = cursor_bg_y;
    console_reset_clip();
    cursor_restore();
    cursor_capture(mx, my);
    cursor_paint(mx, my);
    updated[0] = (console_rect_t){ old_x, old_y, CURSOR_W, CURSOR_H };
    updated[1] = (console_rect_t){ mx, my, CURSOR_W, CURSOR_H };
    console_present_batch(updated, 2);
}

/* ================================================================== */
/* Text helpers                                                        */
/* ================================================================== */

int ui_text_w(const char *s, int sc) { return console_text_w(s, sc); }

void ui_text(int x, int y, const char *s, uint32_t col, int sc) {
    console_text_soft(x, y, s, col, sc);
}
void ui_text_c(int cx, int y, const char *s, uint32_t col, int sc) {
    console_text_soft(cx - ui_text_w(s, sc) / 2, y, s, col, sc);
}
void ui_text_r(int rx, int y, const char *s, uint32_t col, int sc) {
    console_text_soft(rx - ui_text_w(s, sc), y, s, col, sc);
}

void ui_text_fit(int x, int y, int maxw, const char *s, uint32_t col, int sc) {
    if (!s) return;
    if (sc < 1) sc = 1;
    int cw = 8 * sc;
    int maxc = maxw / cw;
    if (maxc <= 0) return;
    int len = 0; while (s[len]) len++;
    if (len <= maxc) { console_text_soft(x, y, s, col, sc); return; }
    if (maxc <= 2) { console_text_soft(x, y, "..", col, sc); return; }
    char buf[72];
    int n = maxc - 2; if (n > 69) n = 69;
    for (int i = 0; i < n; i++) buf[i] = s[i];
    buf[n] = '.'; buf[n + 1] = '.'; buf[n + 2] = 0;
    console_text_soft(x, y, buf, col, sc);
}

void ui_text_fit_c(int cx, int y, int maxw, const char *s, uint32_t col, int sc) {
    int len = 0; while (s && s[len]) len++;
    int w = len * 8 * sc;
    if (w <= maxw) { console_text_soft(cx - w / 2, y, s, col, sc); return; }
    int maxc = maxw / (8 * sc);
    if (maxc <= 0) return;
    char buf[72]; int n = 0;
    if (maxc > 2) { n = maxc - 2; if (n > 69) n = 69; for (int i = 0; i < n; i++) buf[i] = s[i]; }
    buf[n++] = '.'; buf[n++] = '.'; buf[n] = 0;
    console_text_soft(cx - (n * 8 * sc) / 2, y, buf, col, sc);
}

void ui_text_fit_r(int rx, int y, int maxw, const char *s, uint32_t col, int sc) {
    int len = 0; while (s && s[len]) len++;
    int w = len * 8 * sc;
    if (w <= maxw) { console_text_soft(rx - w, y, s, col, sc); return; }
    int maxc = maxw / (8 * sc);
    if (maxc <= 0) return;
    char buf[72]; int n = 0;
    if (maxc > 2) { n = maxc - 2; if (n > 69) n = 69; for (int i = 0; i < n; i++) buf[i] = s[i]; }
    buf[n++] = '.'; buf[n++] = '.'; buf[n] = 0;
    console_text_soft(rx - n * 8 * sc, y, buf, col, sc);
}

void ui_text_in(int x, int y, int w, int h, const char *s, uint32_t col, int sc) {
    int tw = ui_text_w(s, sc), th = 8 * sc;
    int tx = x + (w - tw) / 2, ty = y + (h - th) / 2;
    if (tw > w - 4) { ui_text_fit_c(x + w / 2, ty, w - 4, s, col, sc); return; }
    console_text_soft(tx, ty, s, col, sc);
}

/* ================================================================== */
/* Widgets                                                             */
/* ================================================================== */

void ui_separator(int x, int y, int w) {
    const ui_theme_t *t = ui_theme();
    console_rect(x, y, w, 1, t->border);
}

void ui_card(int x, int y, int w, int h, int r) {
    const ui_theme_t *t = ui_theme();
    console_round_grad(x, y, w, h, r, t->surface, t->surface_lo);
    console_round_border(x, y, w, h, r, 1, t->border, 255);
}

void ui_inset(int x, int y, int w, int h, int r, int focus) {
    const ui_theme_t *t = ui_theme();
    console_round(x, y, w, h, r, t->well);
    if (focus) {
        console_round_border(x, y, w, h, r, 1, t->accent, 255);
        console_round_border(x - 1, y - 1, w + 2, h + 2, r + 1, 1, t->accent, 60);
    } else {
        console_round_border(x, y, w, h, r, 1, t->border2, 255);
    }
}

void ui_tile(int x, int y, int w, int h, int r, int state) {
    const ui_theme_t *t = ui_theme();
    if (state == 2 || state == 3) {
        console_round(x, y, w, h, r, state == 3 ? t->accent_soft2 : t->accent_soft);
        console_round_border(x, y, w, h, r, 1, t->accent, 130);
    } else if (state == 1) {
        console_round(x, y, w, h, r, t->surface2);
    }
}

void ui_button(int x, int y, int w, int h, const char *label, int style, int hover) {
    const ui_theme_t *t = ui_theme();
    int r = h >= 36 ? 10 : 8;
    uint32_t fill = 0, fill_h = 0, fg = t->text, border = 0;
    int border_a = 0;
    switch (style) {
    case UI_BTN_PRIMARY:
        fill = t->accent; fill_h = t->accent_hi; fg = t->on_accent; break;
    case UI_BTN_DANGER:
        fill = t->danger; fill_h = t->danger_hi; fg = 0xFFFFFF; break;
    case UI_BTN_GHOST:
        fill = 0; fill_h = t->surface2; fg = hover ? t->text : t->text_dim; break;
    case UI_BTN_SOFT:
        fill = t->accent_soft; fill_h = t->accent_soft2; fg = t->accent_hi;
        border = t->accent; border_a = 90; break;
    case UI_BTN_DISABLED:
        fill = t->surface; fg = t->text_mute; border = t->border; border_a = 255; break;
    default:
        fill = t->surface2; fill_h = t->surface3; fg = t->text;
        border = t->border2; border_a = 255; break;
    }
    uint32_t c = hover ? fill_h : fill;
    if (c) console_round(x, y, w, h, r, c);
    if (border_a && border) console_round_border(x, y, w, h, r, 1, border, border_a);
    if (!label || !label[0]) return;
    int len = 0; while (label[len]) len++;
    int sc = 2;
    if (len * 16 > w - 12 || h < 24) sc = 1;
    if (sc == 2 && len * 16 > w - 8) sc = 1;
    int tw = len * 8 * sc, th = 8 * sc;
    if (tw > w - 2 && sc == 2) { ui_text_fit_c(x + w / 2, y + (h - th) / 2 - 1, w - 8, label, fg, 2); return; }
    ui_text(x + (w - tw) / 2, y + (h - th) / 2 - (sc == 2 ? 1 : 0), label, fg, sc);
}

void ui_check(int cx, int cy, uint32_t col) {
    console_line(cx - 4, cy, cx - 1, cy + 3, 2, col);
    console_line(cx - 1, cy + 3, cx + 4, cy - 3, 2, col);
}

void ui_format_size(uint32_t bytes, char *out) {
    int p = 0;
    if (bytes < 1024) {
        p = ui_itoa((long long)bytes, out);
        out[p++] = ' '; out[p++] = 'B'; out[p] = 0;
        return;
    }
    if (bytes < 1024u * 1024u) {
        uint32_t tenths = (uint32_t)(((uint64_t)bytes * 10u + 512u) / 1024u);
        p = ui_itoa((long long)(tenths / 10u), out);
        out[p++] = '.'; out[p++] = (char)('0' + tenths % 10);
        out[p++] = ' '; out[p++] = 'K'; out[p++] = 'B'; out[p] = 0;
        return;
    }
    uint32_t tenths = (uint32_t)(((uint64_t)bytes * 10u + 524288u) / (1024u * 1024u));
    p = ui_itoa((long long)(tenths / 10u), out);
    out[p++] = '.'; out[p++] = (char)('0' + tenths % 10);
    out[p++] = ' '; out[p++] = 'M'; out[p++] = 'B'; out[p] = 0;
}

int ui_itoa(long long v, char *out) {
    if (v == 0) { out[0] = '0'; out[1] = 0; return 1; }
    char tmp[24]; int n = 0, p = 0;
    int neg = v < 0;
    unsigned long long u = neg ? (unsigned long long)(-v) : (unsigned long long)v;
    while (u) { tmp[n++] = (char)('0' + (u % 10)); u /= 10; }
    if (neg) out[p++] = '-';
    while (n) out[p++] = tmp[--n];
    out[p] = 0;
    return p;
}

void ui_avatar(int cx, int cy, int r, const char *name, int state) {
    const ui_theme_t *t = ui_theme();
    if (state == 2) console_ring(cx, cy, r + 4, 2, t->accent);
    else if (state == 1) console_ring(cx, cy, r + 4, 1, t->border2);
    if (state == 2) {
        console_circle(cx, cy, r, t->accent_lo);
        console_circle(cx, cy, r - 1, t->accent);
        console_circle_alpha(cx - r / 4, cy - r / 3, r * 5 / 8, t->accent_hi, 70);
    } else {
        console_circle(cx, cy, r, state == 1 ? t->surface3 : t->surface2);
        console_ring_alpha(cx, cy, r, 1, t->border2, 200);
    }
    char c = (name && name[0]) ? name[0] : '?';
    if (c >= 'a' && c <= 'z') c = (char)(c - 32);
    char s[2] = { c, 0 };
    uint32_t fg = (state == 2) ? t->on_accent : t->text_dim;
    int sc = r >= 18 ? 2 : 1;
    int th = 8 * sc;
    console_text_soft(cx - (4 * sc), cy - th / 2 - (sc == 2 ? 1 : 0), s, fg, sc);
}

/* ================================================================== */
/* Icons                                                               */
/* ================================================================== */

static const char glyph_terminal[145] =
    "............"
    "............"
    "..WW........"
    "...WW......."
    "....WW......"
    ".....WW....."
    "....WW......"
    "...WW......."
    "..WW....WW.."
    "........WW.."
    "............"
    "............";

static const char glyph_folder[145] =
    "............"
    "............"
    "..WWWW......"
    "..WWWWWWWW.."
    "..WWWWWWWW.."
    "..WWWWWWWW.."
    "..WWWWWWWW.."
    "..WWWWWWWW.."
    "..WWWWWWWW.."
    "............"
    "............"
    "............";

static const char glyph_gear[145] =
    "............"
    ".....WW....."
    "..W.WWWW.W.."
    "..WWWWWWWW.."
    "...WW..WW..."
    ".WWW....WWW."
    ".WWW....WWW."
    "...WW..WW..."
    "..WWWWWWWW.."
    "..W.WWWW.W.."
    ".....WW....."
    "............";

static const char glyph_calc[145] =
    "............"
    "............"
    "..WWWWWWWW.."
    "..WWWWWWWW.."
    "..WDDDDDDW.."
    "..WWWWWWWW.."
    "..WDWDWDWW.."
    "..WDWDWDWW.."
    "..WDWDWDWW.."
    "..WWWWWWWW.."
    "............"
    "............";

static const char glyph_clock[145] =
    "............"
    "...WWWWWW..."
    "..WW....WW.."
    ".WW..W...WW."
    ".WW..W...WW."
    ".WW..WWW.WW."
    ".WW......WW."
    ".WW......WW."
    "..WW....WW.."
    "...WWWWWW..."
    "............"
    "............";

static const char glyph_notepad[145] =
    "............"
    "..WWWWWWW..."
    "..WWWWWWWW.."
    "..WWWWWWWW.."
    "..WDDDDDDW.."
    "..WWWWWWWW.."
    "..WDDDDDDW.."
    "..WWWWWWWW.."
    "..WDDDDDDW.."
    "..WWWWWWWW.."
    "............"
    "............";

static const char glyph_trash[145] =
    "............"
    "....WWWW...."
    "..WWWWWWWW.."
    "..WWWWWWWW.."
    "..WWWWWWWW.."
    "..WWDWWDWW.."
    "..WWDWWDWW.."
    "..WWDWWDWW.."
    "..WWDWWDWW.."
    "..WWWWWWWW.."
    "............"
    "............";

static const char glyph_install[145] =
    "............"
    ".....WW....."
    ".....WW....."
    ".....WW....."
    "..WWWWWWWW.."
    "...WWWWWW..."
    "....WWWW...."
    ".....WW....."
    "..WW....WW.."
    "..WW....WW.."
    "..WWWWWWWW.."
    "............";

static const char glyph_doc[145] =
    "............"
    "..WWWWWWSS.."
    "..WWWWWWSS.."
    "..WWWWWWWW.."
    "..WWLLLLWW.."
    "..WWWWWWWW.."
    "..WWLLLLWW.."
    "..WWWWWWWW.."
    "..WWLLLLWW.."
    "..WWWWWWWW.."
    "..WWWWWWWW.."
    "............";

static const char glyph_avatar[145] =
    "............"
    "............"
    "....WWWW...."
    "...WWWWWW..."
    "...WWWWWW..."
    "...WWWWWW..."
    "....WWWW...."
    "............"
    "..WWWWWWWW.."
    ".WWWWWWWWWW."
    ".WWWWWWWWWW."
    "............";

static const char glyph_logout[145] =
    "............"
    "..WWWWW....."
    "..WW........"
    "..WW........"
    "..WW........"
    "..WW.....W.."
    "..WW....WW.."
    "..WWWWWWWWW."
    "..WW....WW.."
    "..WW.....W.."
    "..WWWWW....."
    "............";

static const char glyph_restart[145] =
    "............"
    "....WWWW...."
    "...WW..WW..."
    "..WW....WW.."
    "..WW........"
    ".WW......WWW"
    ".WW.......WW"
    ".WW......WWW"
    "..WW....WW.."
    "...WW..WW..."
    "....WWWW...."
    "............";

static const char glyph_power[145] =
    "............"
    ".....WW....."
    "..WW.WW.WW.."
    ".WW..WW..WW."
    ".WW......WW."
    "WW........WW"
    "WW........WW"
    "WW........WW"
    ".WW......WW."
    "..WW....WW.."
    "...WWWWWW..."
    "............";

static const char glyph_panic[145] =
    "............"
    ".....WW....."
    "....WWWW...."
    "....WDDW...."
    "...WWDDWW..."
    "...WWDDWW..."
    "..WWWDDWWW.."
    "..WWWDDWWW.."
    ".WWWWDDWWWW."
    ".WWWW..WWWW."
    "WWWWWWWWWWWW"
    "............";

static const char glyph_tasks[145] =
    "............"
    "............"
    "..........W."
    ".....W....W."
    ".....W....W."
    "..W..W....W."
    "..W..W.W..W."
    "..W..W.W..W."
    "..W..W.W..W."
    "..WWWWWWWWW."
    "............"
    "............";

static const char glyph_calendar[145] =
    "............"
    "..W......W.."
    "..W......W.."
    "..WWWWWWWWW."
    "..WWWWWWWWW."
    "..WDDDDDDDW."
    "..WWWWWWWWW."
    "..WDDWDDWDW."
    "..WWWWWWWWW."
    "..WDDWDDWDW."
    "..WWWWWWWWW."
    "............";

static const char glyph_paint[145] =
    "............"
    "........WW.."
    ".......WWW.."
    "......WWW..."
    ".....WWW...."
    "....WWW....."
    "...WWW......"
    "..WWWW......"
    ".WWWWW......"
    ".WDDDW......"
    "..DDD......."
    "............";

static const char glyph_photos[145] =
    "............"
    "..WWWWWWWW.."
    "..WDDDDDDW.."
    "..WDWDDDDW.."
    "..WDDWWDDW.."
    "..WDDWWDDW.."
    "..WWDDDDWW.."
    "..WDWWWWDW.."
    "..WWWWWWWW.."
    "............"
    "............"
    "............";

static const char glyph_snake[145] =
    "............"
    "............"
    "..WWWW......"
    ".WW..WW....."
    ".WW..WW....."
    ".....WW....."
    "....WW......"
    "...WW......."
    "...WW..WW..."
    "...WWWWWW..."
    "............"
    "............";

static const char glyph_packages[145] =
    "............"
    "....WWWW...."
    "...WW..WW..."
    "..WW....WW.."
    ".WW......WW."
    "WWWWWWWWWWWW"
    "WWWWWWWWWWWW"
    ".WW......WW."
    ".WW..WW..WW."
    ".WW..WW..WW."
    ".WW......WW."
    "..WWWWWWWW..";

static const char glyph_chess[145] =
    "............"
    "....WWWW...."
    "...WWWWWW..."
    "..WWWWWWWW.."
    "..WWWWWWWW.."
    "..WWW..WWW.."
    "...WWWWWW..."
    "..WWWWWW...."
    "..WWWWWWW..."
    ".WWWWWWWWW.."
    "WWWWWWWWWWW."
    "............";

static const char glyph_launchpad[145] =
    ".WWW.DDD.LL."
    ".WWW.DDD.LL."
    ".WWW.DDD.LL."
    "............"
    ".DDD.LLL.WW."
    ".DDD.LLL.WW."
    ".DDD.LLL.WW."
    "............"
    ".LLL.WWW.DD."
    ".LLL.WWW.DD."
    ".LLL.WWW.DD."
    "............";

struct tile_def { uint32_t top, bot, g1, g2; const char *g; };
static const struct tile_def tile_defs[17] = {
    { 0x2A3B57, 0x0D1524, 0x5EEAD4, 0x0F172A, glyph_terminal }, /* terminal */
    { 0xFCD34D, 0xEA8A0C, 0xFFFFFF, 0xCA6A06, glyph_folder },   /* files */
    { 0x8292AC, 0x3B4A63, 0xEDF2F9, 0x475569, glyph_gear },     /* settings */
    { 0x8B93FF, 0x4A42D6, 0xFFFFFF, 0x3730A3, glyph_calc },     /* calculator */
    { 0x4CC9F5, 0x0B74B8, 0xFFFFFF, 0x075985, glyph_clock },    /* clock */
    { 0x4ADE9A, 0x0A8F5F, 0xFFFFFF, 0x047857, glyph_notepad },  /* notepad */
    { 0xFB8597, 0xBE123C, 0xFFFFFF, 0x9F1239, glyph_trash },    /* trash */
    { 0, 0, 0, 0, 0 },                                          /* about -> logo */
    { 0x3FD9C4, 0x0E8578, 0xFFFFFF, 0x0B6B60, glyph_install },  /* install */
    { 0x3DDC97, 0x0E8F67, 0xFFFFFF, 0x0A6B4D, glyph_tasks },    /* tasks */
    { 0xF87171, 0xC11C1C, 0xFFFFFF, 0x991B1B, glyph_calendar }, /* calendar */
    { 0xF472B6, 0xBE185D, 0xFFFFFF, 0x9D174D, glyph_paint },    /* paint */
    { 0x60A5FA, 0x1D4ED8, 0xFFFFFF, 0x1E40AF, glyph_photos },   /* photos */
    { 0xA3E635, 0x4D7C0F, 0xFFFFFF, 0x3F6212, glyph_snake },    /* snake */
    { 0xA78BFA, 0x6D28D9, 0xFFFFFF, 0x5B21B6, glyph_packages }, /* packages */
    { 0xE5C07B, 0x8B5E34, 0xFFF8E7, 0x4A2E14, glyph_chess },    /* chess */
    { 0x475569, 0x1E293B, 0xFFFFFF, 0x94A3B8, glyph_launchpad }, /* launchpad */
};

static void draw_glyph(const char *g, int x, int y, int size, uint32_t c1, uint32_t c2, uint32_t c3) {
    int sc = size / 12; if (sc < 1) sc = 1;
    int gs = 12 * sc;
    int ox = x + (size - gs) / 2, oy = y + (size - gs) / 2;
    for (int gy = 0; gy < 12; gy++) {
        for (int gx = 0; gx < 12; gx++) {
            char ch = g[gy * 12 + gx];
            uint32_t col;
            if (ch == 'W') col = c1;
            else if (ch == 'D') col = c2;
            else if (ch == 'L') col = c3;
            else continue;
            console_rect(ox + gx * sc, oy + gy * sc, sc, sc, col);
        }
    }
}

void ui_logo(int cx, int cy, int r) {
    if (r < 4) return;
    const ui_theme_t *t = ui_theme();
    console_circle_alpha(cx, cy, r + 2, t->accent, 36);
    console_circle(cx, cy, r, t->accent_lo);
    console_circle(cx, cy, r - 1, t->accent);
    console_circle_alpha(cx - r / 4, cy - r / 3, (r * 5) / 8, t->accent_hi, 80);
    int thick = r / 6; if (thick < 2) thick = 2;
    int halfw = (r * 58) / 100;
    int waves = 2;
    for (int wi = 0; wi < waves; wi++) {
        int y0 = cy + (wi == 0 ? (r * 18) / 100 : (r * 48) / 100);
        int amp = (r * (wi == 0 ? 12 : 10)) / 100;
        if (amp < 1) amp = 1;
        int col = 0xFFFFFF;
        int alpha = wi == 0 ? 235 : 150;
        int th = wi == 0 ? thick : (thick > 2 ? thick - 1 : 2);
        int segs = 16;
        int px = cx - halfw, py = y0;
        for (int i = 1; i <= segs; i++) {
            int nx = cx - halfw + (2 * halfw * i) / segs;
            int ny = y0 + (amp * ui_sin((i * 256) & 1023)) / 256;
            console_line_alpha(px, py, nx, ny, th, col, alpha);
            px = nx; py = ny;
        }
    }
}

void ui_icon(int icon, int x, int y, int size) {
    if (size <= 0) return;
    const ui_theme_t *t = ui_theme();
    if (icon == UI_ICON_LOGO || icon == UI_ICON_ABOUT) {
        ui_logo(x + size / 2, y + size / 2, size / 2 - (size >= 24 ? 1 : 0));
        return;
    }
    if (icon == UI_ICON_AVATAR) { draw_glyph(glyph_avatar, x, y, size, 0xFFFFFF, 0xFFFFFF, 0xFFFFFF); return; }
    if (icon == UI_ICON_DOC) { draw_glyph(glyph_doc, x, y, size, 0xF3F7FD, 0xAFC0D6, t->accent); return; }
    if (icon == UI_ICON_LOGOUT) { draw_glyph(glyph_logout, x, y, size, t->text_dim, t->text_dim, t->text_dim); return; }
    if (icon == UI_ICON_RESTART) { draw_glyph(glyph_restart, x, y, size, t->accent_hi, t->accent_hi, t->accent_hi); return; }
    if (icon == UI_ICON_POWER) { draw_glyph(glyph_power, x, y, size, t->text, t->text, t->text); return; }
    if (icon == UI_ICON_PANIC) { draw_glyph(glyph_panic, x, y, size, t->danger_text, 0x000000, t->danger_text); return; }
    if (icon == UI_ICON_FOLDER) { draw_glyph(glyph_folder, x, y, size, t->accent, t->accent_lo, t->accent_lo); return; }
    const struct tile_def *d;
    if (icon == UI_ICON_CHESS) d = &tile_defs[15];
    else if (icon == UI_ICON_LAUNCHPAD) d = &tile_defs[16];
    else if (icon >= 0 && icon <= 14) d = &tile_defs[icon];
    else return;
    int r = size / 4; if (r < 2) r = 2;
    console_round_grad(x, y, size, size, r, d->top, d->bot);
    console_round_border(x, y, size, size, r, 1, 0xFFFFFF, 40);
    draw_glyph(d->g, x, y, size, d->g1, d->g2, d->g1);
}

void ui_icon_c(int icon, int cx, int cy, int size) {
    ui_icon(icon, cx - size / 2, cy - size / 2, size);
}

/* ================================================================== */
/* Date & time                                                         */
/* ================================================================== */

int ui_sin(int t) {
    t &= 1023;
    int x = (t < 512) ? t : t - 512;
    int q = x - 256;
    int v = 256 - ((q * q) >> 8);
    return (t < 512) ? v : -v;
}
int ui_cos(int t) { return ui_sin(t + 256); }

static const char *const day_names[7] = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };
static const char *const day_short[7] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
static const char *const mon_names[12] = { "January", "February", "March", "April", "May", "June",
                                           "July", "August", "September", "October", "November", "December" };
static const char *const mon_short[12] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                           "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };

static void s_cat(char *d, int *p, const char *s) { while (*s) d[(*p)++] = *s++; }
static void s_num(char *d, int *p, int v) {
    char tmp[8]; int n = 0;
    if (v == 0) tmp[n++] = '0';
    while (v > 0) { tmp[n++] = (char)('0' + v % 10); v /= 10; }
    while (n) d[(*p)++] = tmp[--n];
}

static int date_weekday(int y, int m, int dd) {
    static const int t[] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
    int yy = y - (m < 3 ? 1 : 0);
    int w = (yy + yy / 4 - yy / 100 + yy / 400 + t[m - 1] + dd) % 7;
    return w < 0 ? w + 7 : w;
}

static int date_month_days(int y, int m) {
    static const int days[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    if (m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0)) return 29;
    return days[m - 1];
}

static int date_parts(int *year, int *mon, int *day) {
    char d[12]; console_read_date(d);
    int y = 0, m = 0, dd = 0;
    for (int i = 0; i < 4; i++) if (d[i] >= '0' && d[i] <= '9') y = y * 10 + (d[i] - '0');
    if (d[5] >= '0' && d[5] <= '9') m = (d[5] - '0') * 10 + (d[6] - '0');
    if (d[8] >= '0' && d[8] <= '9') dd = (d[8] - '0') * 10 + (d[9] - '0');
    if (m < 1 || m > 12) m = 1;
    if (dd < 1 || dd > date_month_days(y, m)) dd = 1;
    if (tz_minutes_offset) {
        char c[9]; console_read_clock(c);
        int h = (c[0] - '0') * 10 + c[1] - '0';
        int min = (c[3] - '0') * 10 + c[4] - '0';
        int local = h * 60 + min + tz_minutes_offset;
        if (local < 0) {
            if (--dd < 1) {
                if (--m < 1) { m = 12; y--; }
                dd = date_month_days(y, m);
            }
        } else if (local >= 24 * 60) {
            if (++dd > date_month_days(y, m)) {
                dd = 1;
                if (++m > 12) { m = 1; y++; }
            }
        }
    }
    *year = y; *mon = m; *day = dd;
    return date_weekday(y, m, dd);
}

void ui_date_local(int *year, int *month, int *day) {
    int y, m, d;
    date_parts(&y, &m, &d);
    if (year) *year = y;
    if (month) *month = m;
    if (day) *day = d;
}

void ui_time_str(char *out, int with_seconds) {
    char b[9]; console_read_clock(b);
    int hh = (b[0] - '0') * 10 + (b[1] - '0');
    int mm = (b[3] - '0') * 10 + (b[4] - '0');
    int ss = (b[6] - '0') * 10 + (b[7] - '0');
    int local = hh * 60 + mm + tz_minutes_offset;
    while (local < 0) local += 24 * 60;
    while (local >= 24 * 60) local -= 24 * 60;
    hh = local / 60;
    mm = local % 60;
    if (hh < 0) hh = 0;
    if (hh > 23) hh = 23;
    if (mm < 0) mm = 0;
    if (mm > 59) mm = 59;
    if (ss < 0) ss = 0;
    if (ss > 59) ss = 59;
    out[0] = (char)('0' + hh / 10); out[1] = (char)('0' + hh % 10);
    out[2] = ':';
    out[3] = (char)('0' + mm / 10); out[4] = (char)('0' + mm % 10);
    if (with_seconds) {
        out[5] = ':';
        out[6] = (char)('0' + ss / 10); out[7] = (char)('0' + ss % 10);
        out[8] = 0;
    } else out[5] = 0;
}

void ui_timezone_str(char *out) {
    int v = tz_minutes_offset;
    int p = 0;
    out[p++] = 'U'; out[p++] = 'T'; out[p++] = 'C';
    out[p++] = v < 0 ? '-' : '+';
    if (v < 0) v = -v;
    int hours = v / 60, minutes = v % 60;
    out[p++] = (char)('0' + hours / 10);
    out[p++] = (char)('0' + hours % 10);
    out[p++] = ':';
    out[p++] = (char)('0' + minutes / 10);
    out[p++] = (char)('0' + minutes % 10);
    out[p] = 0;
}

void ui_date_short(char *out) {
    int y, m, d; int w = date_parts(&y, &m, &d);
    int p = 0;
    s_cat(out, &p, day_short[w]); s_cat(out, &p, ", ");
    s_cat(out, &p, mon_short[m - 1]); out[p++] = ' ';
    s_num(out, &p, d); out[p] = 0;
}

void ui_date_long(char *out) {
    int y, m, d; int w = date_parts(&y, &m, &d);
    int p = 0;
    s_cat(out, &p, day_names[w]); s_cat(out, &p, ", ");
    s_num(out, &p, d); out[p++] = ' ';
    s_cat(out, &p, mon_names[m - 1]); out[p++] = ' ';
    s_num(out, &p, y); out[p] = 0;
}

/* ================================================================== */
/* Wallpapers                                                          */
/* ================================================================== */

static uint32_t wp_isqrt(uint64_t n) {
    uint64_t res = 0, bit = 1ULL << 62;
    while (bit > n) bit >>= 2;
    while (bit) {
        if (n >= res + bit) { n -= res + bit; res = (res >> 1) + bit; }
        else res >>= 1;
        bit >>= 2;
    }
    return (uint32_t)res;
}

static void wp_gradient3(uint32_t *dst, int w, int h, int stride, uint32_t top, uint32_t mid, uint32_t bot) {
    for (int y = 0; y < h; y++) {
        int tt = (h > 1) ? (y * 255) / (h - 1) : 0;
        uint32_t c = (tt < 128) ? ui_mix(top, mid, (tt * 255) / 127) : ui_mix(mid, bot, ((tt - 128) * 255) / 127);
        uint32_t *row = dst + (size_t)y * stride;
        for (int x = 0; x < w; x++) row[x] = c;
    }
}

static void wp_glow(uint32_t *dst, int w, int h, int stride, int cx, int cy, int rx, int ry, uint32_t col, int strength) {
    if (rx <= 0 || ry <= 0 || strength <= 0) return;
    int x0 = cx - rx, x1 = cx + rx;
    if (x0 < 0) x0 = 0;
    if (x1 > w - 1) x1 = w - 1;
    int y0 = cy - ry, y1 = cy + ry;
    if (y0 < 0) y0 = 0;
    if (y1 > h - 1) y1 = h - 1;
    for (int y = y0; y <= y1; y++) {
        int dy = ((y - cy) * 256) / ry;
        uint32_t *row = dst + (size_t)y * stride;
        for (int x = x0; x <= x1; x++) {
            int dx = ((x - cx) * 256) / rx;
            int d2 = dx * dx + dy * dy;
            if (d2 >= 65536) continue;
            int f = 65536 - d2;
            int t = f >> 8;
            int a = (t * t) >> 8;
            a = (a * strength) >> 8;
            if (a <= 0) continue;
            if (a > 255) a = 255;
            row[x] = console_blend(row[x], col, a);
        }
    }
}

static void wp_disc(uint32_t *dst, int w, int h, int stride, int cx, int cy, int r, uint32_t col, int alpha) {
    if (r <= 0) return;
    int x0 = cx - r - 1, x1 = cx + r + 1, y0 = cy - r - 1, y1 = cy + r + 1;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > w - 1) x1 = w - 1;
    if (y1 > h - 1) y1 = h - 1;
    for (int y = y0; y <= y1; y++) {
        int dy = 2 * y + 1 - 2 * cy;
        uint32_t *row = dst + (size_t)y * stride;
        for (int x = x0; x <= x1; x++) {
            int dx = 2 * x + 1 - 2 * cx;
            uint64_t d2 = (uint64_t)(dx * dx + dy * dy);
            int dpx = (int)(wp_isqrt(d2 << 16) >> 1);
            int a = 128 + r * 256 - dpx;
            if (a <= 0) continue;
            if (a > 255) a = 255;
            if (alpha < 255) a = (a * alpha) / 255;
            row[x] = console_blend(row[x], col, a);
        }
    }
}

static void wp_ribbon(uint32_t *dst, int w, int h, int stride, int base, int amp1, int phase1,
                      int amp2, int phase2, int freq, int thick, uint32_t col, int strength) {
    if (thick <= 0) return;
    for (int x = 0; x < w; x++) {
        int u = (x * 1024) / w;
        int ry = base + (amp1 * ui_sin((freq * u + phase1) & 1023)) / 256
                      + (amp2 * ui_sin(((freq * 2) * u + phase2) & 1023)) / 256;
        int y0 = ry - thick; if (y0 < 0) y0 = 0;
        int y1 = ry + thick; if (y1 > h - 1) y1 = h - 1;
        for (int y = y0; y <= y1; y++) {
            int d = y - ry; if (d < 0) d = -d;
            int f = thick - d;
            int a = (f * f * strength) / (thick * thick);
            if (a <= 0) continue;
            if (a > 255) a = 255;
            uint32_t *p = dst + (size_t)y * stride + x;
            *p = console_blend(*p, col, a);
        }
    }
}

static void wp_stars(uint32_t *dst, int w, int h, int stride, int count, int maxy, uint32_t seed) {
    uint32_t s = seed | 1u;
    int span = (maxy > 0 && maxy < h) ? maxy : h;
    if (span < 1) span = 1;
    for (int i = 0; i < count; i++) {
        s = s * 1664525u + 1013904223u; int x = (int)((s >> 16) % (uint32_t)w);
        s = s * 1664525u + 1013904223u; int y = (int)((s >> 16) % (uint32_t)span);
        s = s * 1664525u + 1013904223u; int br = 70 + (int)((s >> 24) % 156u);
        uint32_t *p = dst + (size_t)y * stride + x;
        *p = console_blend(*p, 0xFFFFFF, br);
        if (br > 185) {
            if (x + 1 < w) { p = dst + (size_t)y * stride + x + 1; *p = console_blend(*p, 0xFFFFFF, br / 2); }
            if (y + 1 < h) { p = dst + (size_t)(y + 1) * stride + x; *p = console_blend(*p, 0xFFFFFF, br / 2); }
            if (x + 1 < w && y + 1 < h) { p = dst + (size_t)(y + 1) * stride + x + 1; *p = console_blend(*p, 0xFFFFFF, br / 3); }
        }
    }
}

static void wp_hills(uint32_t *dst, int w, int h, int stride, int base_pct, int amp, int phase,
                     int freq, uint32_t col, int alpha) {
    for (int x = 0; x < w; x++) {
        int u = (x * 1024) / w;
        int hy = (h * base_pct) / 100
               + (amp * ui_sin((freq * u + phase) & 1023)) / 256
               + (amp * ui_sin((freq * 3 * u + phase * 3) & 1023)) / 512;
        if (hy < 0) hy = 0;
        for (int y = hy; y < h; y++) {
            uint32_t *p = dst + (size_t)y * stride + x;
            *p = console_blend(*p, col, alpha);
        }
    }
}

static void wp_waves(uint32_t *dst, int w, int h, int stride, int base_pct, int amp, int phase,
                     int freq, uint32_t col, uint32_t crest, int alpha) {
    for (int x = 0; x < w; x++) {
        int u = (x * 1024) / w;
        int hy = (h * base_pct) / 100
               + (amp * ui_sin((freq * u + phase) & 1023)) / 256
               + (amp * ui_sin((freq * 2 * u + phase * 2 + 300) & 1023)) / 384;
        if (hy < 0) hy = 0;
        for (int y = hy; y < h; y++) {
            uint32_t *p = dst + (size_t)y * stride + x;
            *p = console_blend(*p, col, alpha);
        }
        if (hy < h) {
            uint32_t *p = dst + (size_t)hy * stride + x;
            *p = console_blend(*p, crest, 130);
            if (hy + 1 < h) { p = dst + (size_t)(hy + 1) * stride + x; *p = console_blend(*p, crest, 55); }
        }
    }
}

static const int8_t wp_bayer[4][4] = {
    { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 }
};

static void wp_finish(uint32_t *dst, int w, int h, int stride, int strength) {
    for (int y = 0; y < h; y++) {
        int vy = ((2 * y + 1 - h) * 256) / h;
        uint32_t *row = dst + (size_t)y * stride;
        int by = y & 3;
        for (int x = 0; x < w; x++) {
            int vx = ((2 * x + 1 - w) * 256) / w;
            int r2 = vx * vx + vy * vy;
            int dark = 0;
            if (r2 > 24000) {
                dark = ((r2 - 24000) * strength) / (131072 - 24000);
                if (dark > 110) dark = 110;
            }
            int fac = 255 - dark;
            int dith = ((wp_bayer[by][x & 3] * 5) >> 4) - 2;
            uint32_t c = row[x];
            int r = (int)((c >> 16) & 255) * fac / 255 + dith;
            int g = (int)((c >> 8) & 255) * fac / 255 + dith;
            int b = (int)(c & 255) * fac / 255 + dith;
            if (r < 0) r = 0;
            if (r > 255) r = 255;
            if (g < 0) g = 0;
            if (g > 255) g = 255;
            if (b < 0) b = 0;
            if (b > 255) b = 255;
            row[x] = ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
        }
    }
}

static const char *const wall_names[UI_WALL_COUNT] = {
    "Midnight", "Aurora", "Nebula", "Graphite", "Dawn", "Ocean", "Sunset", "Forest",
    "Alpine", "Desert"
};

static int wall_index(int idx) {
    idx %= UI_WALL_COUNT;
    return idx < 0 ? idx + UI_WALL_COUNT : idx;
}

const char *ui_wall_name(int idx) { return wall_names[wall_index(idx)]; }

void ui_wallpaper(uint32_t *dst, int w, int h, int stride, int mode, int idx, uint32_t top, uint32_t bot) {
    if (!dst || w <= 0 || h <= 0) return;
    int area = w * h;
    int stars = area / 4200;
    if (stars < 6) stars = 6;
    if (stars > 170) stars = 170;
    if (mode == 1) {
        wp_gradient3(dst, w, h, stride, top, ui_mix(top, bot, 128), bot);
        wp_glow(dst, w, h, stride, w / 5, h * 22 / 100, w * 45 / 100, h * 45 / 100, 0xFFFFFF, 34);
        wp_glow(dst, w, h, stride, w * 82 / 100, h * 78 / 100, w * 42 / 100, h * 42 / 100, bot, 60);
        wp_stars(dst, w, h, stride, stars / 2, h * 65 / 100, 0x51A7u);
        wp_finish(dst, w, h, stride, 70);
        return;
    }
    switch (wall_index(idx)) {
    case 0: /* Midnight */
        wp_gradient3(dst, w, h, stride, 0x060B1C, 0x0E1E3F, 0x25497F);
        wp_glow(dst, w, h, stride, w * 78 / 100, h * 24 / 100, w * 44 / 100, h * 44 / 100, 0x3DA5F4, 120);
        wp_glow(dst, w, h, stride, w * 12 / 100, h * 84 / 100, w * 44 / 100, h * 46 / 100, 0x7C5CFF, 115);
        wp_glow(dst, w, h, stride, w * 54 / 100, h * 60 / 100, w * 20 / 100, h * 20 / 100, 0x22D3EE, 60);
        wp_stars(dst, w, h, stride, stars, h * 78 / 100, 0x1A2B3Cu);
        wp_finish(dst, w, h, stride, 78);
        break;
    case 1: /* Aurora */
        wp_gradient3(dst, w, h, stride, 0x030D1A, 0x072230, 0x0E3B3A);
        wp_glow(dst, w, h, stride, w * 24 / 100, h * 80 / 100, w * 52 / 100, h * 46 / 100, 0x2DD4BF, 80);
        wp_glow(dst, w, h, stride, w * 82 / 100, h * 32 / 100, w * 44 / 100, h * 42 / 100, 0x4ADE80, 64);
        wp_stars(dst, w, h, stride, stars, h * 70 / 100, 0x2B5C7Du);
        wp_ribbon(dst, w, h, stride, h * 30 / 100, h * 9 / 100, 120, h * 5 / 100, 470, 1, h * 7 / 100 + 2, 0x34D399, 150);
        wp_ribbon(dst, w, h, stride, h * 42 / 100, h * 10 / 100, 560, h * 4 / 100, 920, 1, h * 5 / 100 + 2, 0x22D3EE, 120);
        wp_ribbon(dst, w, h, stride, h * 22 / 100, h * 8 / 100, 880, h * 4 / 100, 40, 2, h * 4 / 100 + 2, 0x8B7CF6, 80);
        wp_ribbon(dst, w, h, stride, h * 55 / 100, h * 7 / 100, 320, h * 3 / 100, 700, 1, h * 4 / 100 + 2, 0x6EE7B7, 80);
        wp_finish(dst, w, h, stride, 76);
        break;
    case 2: /* Nebula */
        wp_gradient3(dst, w, h, stride, 0x0B0620, 0x231046, 0x451C6B);
        wp_glow(dst, w, h, stride, w * 28 / 100, h * 32 / 100, w * 42 / 100, h * 44 / 100, 0xE879F9, 105);
        wp_glow(dst, w, h, stride, w * 76 / 100, h * 64 / 100, w * 46 / 100, h * 46 / 100, 0x8B7CF6, 125);
        wp_glow(dst, w, h, stride, w * 56 / 100, h * 16 / 100, w * 30 / 100, h * 30 / 100, 0x3B82F6, 70);
        wp_glow(dst, w, h, stride, w * 16 / 100, h * 82 / 100, w * 26 / 100, h * 26 / 100, 0xF472B6, 60);
        wp_stars(dst, w, h, stride, stars + stars / 3, h, 0x6E2A91u);
        wp_ribbon(dst, w, h, stride, h * 70 / 100, h * 5 / 100, 300, h * 3 / 100, 720, 1, h * 4 / 100 + 2, 0xE879F9, 48);
        wp_finish(dst, w, h, stride, 84);
        break;
    case 3: /* Graphite */
        wp_gradient3(dst, w, h, stride, 0x0A0D14, 0x161D2A, 0x2B3548);
        wp_glow(dst, w, h, stride, w * 72 / 100, h * 24 / 100, w * 46 / 100, h * 46 / 100, 0x5B84C4, 78);
        wp_glow(dst, w, h, stride, w * 18 / 100, h * 82 / 100, w * 42 / 100, h * 44 / 100, 0x64748B, 62);
        wp_stars(dst, w, h, stride, stars / 2, h * 60 / 100, 0x3C4A5Eu);
        wp_ribbon(dst, w, h, stride, h * 30 / 100, h * 3 / 100, 200, h * 1 / 100, 600, 1, h * 2 / 100 + 1, 0xBFD4F2, 34);
        wp_ribbon(dst, w, h, stride, h * 40 / 100, h * 3 / 100, 700, h * 1 / 100, 150, 1, h * 2 / 100 + 1, 0x8FA9D0, 24);
        wp_finish(dst, w, h, stride, 80);
        break;
    case 4: /* Dawn */
        wp_gradient3(dst, w, h, stride, 0x1E1444, 0x6D2B5C, 0xF08A5D);
        wp_stars(dst, w, h, stride, stars / 2, h * 46 / 100, 0x4A2C6Bu);
        wp_glow(dst, w, h, stride, w * 50 / 100, h * 66 / 100, w * 46 / 100, h * 40 / 100, 0xFFD08A, 170);
        wp_disc(dst, w, h, stride, w * 50 / 100, h * 64 / 100, h * 11 / 100, 0xFFF0D2, 255);
        wp_glow(dst, w, h, stride, w * 50 / 100, h * 64 / 100, w * 18 / 100, h * 18 / 100, 0xFFFFFF, 80);
        wp_hills(dst, w, h, stride, 82, h * 4 / 100, 240, 1, 0x2E1738, 235);
        wp_hills(dst, w, h, stride, 90, h * 3 / 100, 720, 2, 0x150B20, 250);
        wp_finish(dst, w, h, stride, 72);
        break;
    case 5: /* Ocean */
        wp_gradient3(dst, w, h, stride, 0x03162B, 0x0A3B63, 0x0F7FA8);
        wp_stars(dst, w, h, stride, stars, h * 52 / 100, 0x1F5E8Au);
        wp_glow(dst, w, h, stride, w * 72 / 100, h * 24 / 100, w * 42 / 100, h * 42 / 100, 0x67E8F9, 90);
        wp_glow(dst, w, h, stride, w * 22 / 100, h * 60 / 100, w * 40 / 100, h * 40 / 100, 0x2563EB, 70);
        wp_waves(dst, w, h, stride, 64, h * 3 / 100, 100, 1, 0x0F6A96, 0x7DD3FC, 235);
        wp_waves(dst, w, h, stride, 74, h * 4 / 100, 480, 1, 0x0A4C72, 0x5BC0EB, 245);
        wp_waves(dst, w, h, stride, 85, h * 3 / 100, 860, 2, 0x063352, 0x38A3D1, 255);
        wp_finish(dst, w, h, stride, 76);
        break;
    case 6: /* Sunset */
        wp_gradient3(dst, w, h, stride, 0x160B2E, 0x6B1E56, 0xFF7A45);
        wp_stars(dst, w, h, stride, stars, h * 40 / 100, 0x7A2C64u);
        wp_glow(dst, w, h, stride, w * 50 / 100, h * 62 / 100, w * 48 / 100, h * 40 / 100, 0xFFB86B, 170);
        wp_disc(dst, w, h, stride, w * 50 / 100, h * 61 / 100, h * 13 / 100, 0xFFE6B8, 255);
        wp_ribbon(dst, w, h, stride, h * 54 / 100, h * 2 / 100, 150, h * 1 / 100, 0, 1, h * 2 / 100 + 1, 0xFFC38F, 70);
        wp_ribbon(dst, w, h, stride, h * 66 / 100, h * 2 / 100, 640, h * 1 / 100, 0, 1, h * 2 / 100 + 2, 0xFF9A6B, 90);
        wp_ribbon(dst, w, h, stride, h * 74 / 100, h * 2 / 100, 320, h * 1 / 100, 0, 1, h * 2 / 100 + 2, 0xC2506E, 80);
        wp_hills(dst, w, h, stride, 82, h * 5 / 100, 300, 1, 0x2B0F33, 240);
        wp_hills(dst, w, h, stride, 90, h * 3 / 100, 800, 2, 0x120718, 252);
        wp_finish(dst, w, h, stride, 72);
        break;
    default: /* Forest */
        wp_gradient3(dst, w, h, stride, 0x051A17, 0x0C3B2E, 0x1C7A55);
        wp_glow(dst, w, h, stride, w * 30 / 100, h * 28 / 100, w * 46 / 100, h * 46 / 100, 0x6EE7B7, 88);
        wp_glow(dst, w, h, stride, w * 80 / 100, h * 76 / 100, w * 44 / 100, h * 44 / 100, 0x2DD4BF, 82);
        wp_stars(dst, w, h, stride, stars / 2, h * 55 / 100, 0x1F6B55u);
        wp_ribbon(dst, w, h, stride, h * 38 / 100, h * 8 / 100, 240, h * 4 / 100, 600, 1, h * 6 / 100 + 2, 0x34D399, 125);
        wp_ribbon(dst, w, h, stride, h * 50 / 100, h * 9 / 100, 760, h * 4 / 100, 180, 1, h * 5 / 100 + 2, 0xA3E635, 64);
        wp_ribbon(dst, w, h, stride, h * 28 / 100, h * 7 / 100, 480, h * 3 / 100, 880, 2, h * 4 / 100 + 2, 0x6EE7B7, 86);
        wp_finish(dst, w, h, stride, 78);
        break;
    case 8: /* Alpine */
        wp_gradient3(dst, w, h, stride, 0x10233F, 0x527C9D, 0xD9E8F2);
        wp_glow(dst, w, h, stride, w * 72 / 100, h * 24 / 100, w * 46 / 100, h * 44 / 100, 0xEAF8FF, 145);
        wp_disc(dst, w, h, stride, w * 72 / 100, h * 24 / 100, h * 9 / 100, 0xFFF2C6, 235);
        wp_hills(dst, w, h, stride, 64, h * 14 / 100, 360, 2, 0xB7D3E3, 235);
        wp_hills(dst, w, h, stride, 78, h * 11 / 100, 90, 1, 0x5F91B0, 245);
        wp_hills(dst, w, h, stride, 91, h * 5 / 100, 660, 2, 0x173954, 255);
        wp_finish(dst, w, h, stride, 62);
        break;
    case 9: /* Desert */
        wp_gradient3(dst, w, h, stride, 0x34254F, 0xBA5E58, 0xF3B36E);
        wp_glow(dst, w, h, stride, w * 72 / 100, h * 30 / 100, w * 35 / 100, h * 38 / 100, 0xFFD28A, 145);
        wp_disc(dst, w, h, stride, w * 72 / 100, h * 32 / 100, h * 8 / 100, 0xFFE8AF, 255);
        wp_hills(dst, w, h, stride, 70, h * 8 / 100, 260, 1, 0xD98262, 235);
        wp_hills(dst, w, h, stride, 82, h * 8 / 100, 760, 2, 0xA94C4E, 245);
        wp_hills(dst, w, h, stride, 92, h * 4 / 100, 100, 1, 0x4B2645, 255);
        wp_finish(dst, w, h, stride, 72);
        break;
    }
}

static uint32_t wall_thumbs[UI_WALL_COUNT][UI_THUMB_W * UI_THUMB_H];
static uint8_t wall_thumbs_ok[UI_WALL_COUNT];

const uint32_t *ui_wall_thumb(int idx) {
    idx = wall_index(idx);
    if (!wall_thumbs_ok[idx]) {
        ui_wallpaper(wall_thumbs[idx], UI_THUMB_W, UI_THUMB_H, UI_THUMB_W, 0, idx, 0, 0);
        wall_thumbs_ok[idx] = 1;
    }
    return wall_thumbs[idx];
}
