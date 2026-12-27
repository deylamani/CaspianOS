#include <stdint.h>
#include "setwin.h"
#include "ui.h"
#include "wm.h"
#include "console.h"
#include "fs.h"
#include "kstring.h"
#include "users.h"
#include "keyboard.h"
#include "gui.h"

int theme_dark = 1;
int accent_idx = 0;
int wall_idx = 0;
int wall_mode = 0;
int tz_offset = 3;
int tz_minutes_offset = 210;
uint32_t wall_top = 0x1A2A4A;
uint32_t wall_bot = 0x3A5A8A;

#define ACCENT_COUNT 6
static const uint32_t accents[ACCENT_COUNT] = {
    0x3DA5F4, 0x2DD4BF, 0x4CD97B, 0x8B7CF6, 0xF472B6, 0xF5B93D
};
static const char *const accent_names[ACCENT_COUNT] = {
    "Sky", "Teal", "Mint", "Violet", "Rose", "Amber"
};
static int set_id = -1;
static int tab;             /* 0 appearance, 1 wallpaper, 2 region, 3 accounts, 4 about */
static int editing;         /* 0=none, 1=top, 2=bot, 3=new user name */
static char hex_top[8], hex_bot[8];
static char nuf_name[32];
static int nuf_len;

static void set_timezone_minutes(int minutes) {
    if (minutes < -720) minutes = -720;
    if (minutes > 720) minutes = 720;
    tz_minutes_offset = minutes;
    tz_offset = minutes / 60;
}

static int parse_hex(const char *s, uint32_t *out) {
    if (*s == '#') s++;
    uint32_t v = 0; int n = 0;
    while (*s && n < 6) {
        char c = *s++; int nib;
        if (c >= '0' && c <= '9') nib = c - '0';
        else if (c >= 'a' && c <= 'f') nib = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') nib = c - 'A' + 10;
        else return 0;
        v = (v << 4) | (uint32_t)nib; n++;
    }
    if (n == 6) { *out = v; return 1; }
    return 0;
}
static void int_to_hex(uint32_t v, char *out) {
    out[0] = '#';
    for (int i = 0; i < 6; i++) {
        int nib = (int)((v >> ((5 - i) * 4)) & 0xF);
        out[1 + i] = (char)(nib < 10 ? '0' + nib : 'a' + nib - 10);
    }
    out[7] = 0;
}
static int save_conf(void);

static void apply(void) {
    uint32_t bg = theme_dark ? 0x1A2A4A : 0xE8ECF5;
    uint32_t panel = theme_dark ? 0x142B4D : 0xFFFFFF;
    uint32_t fg = theme_dark ? 0xD6E4F5 : 0x1A1A1A;
    int ai = accent_idx; if (ai < 0 || ai >= ACCENT_COUNT) ai = 0;
    wm_set_style(wm_style());
    wm_set_theme(bg, panel, fg, accents[ai]);
}
void setwin_toggle_theme(void) {
    theme_dark = !theme_dark;
    apply();
    if (save_conf() == FS_OK)
        gui_notify(theme_dark ? "Dark theme enabled" : "Light theme enabled");
}
static int save_conf_impl(int notify) {
    char buf[280]; int p = 0;
    const char *th = theme_dark ? "theme=dark\n" : "theme=light\n";
    while (*th) buf[p++] = *th++;
    const char *keys[] = { "accent=", "wall=", "wallmode=", "tz=" };
    char vals[4][8];
    vals[0][0] = (char)('0' + accent_idx); vals[0][1] = 0;
    vals[1][0] = (char)('0' + (wall_idx % UI_WALL_COUNT)); vals[1][1] = 0;
    vals[2][0] = (char)('0' + wall_mode); vals[2][1] = 0;
    { int v = tz_offset; int q = 0; if (v < 0) { vals[3][q++] = '-'; v = -v; } if (v >= 10) vals[3][q++] = (char)('0' + v / 10); vals[3][q++] = (char)('0' + v % 10); vals[3][q] = 0; }
    for (int k = 0; k < 4; k++) {
        const char *kk = keys[k]; while (*kk) buf[p++] = *kk++;
        const char *vv = vals[k]; while (*vv) buf[p++] = *vv++;
        buf[p++] = '\n';
    }
    const char *tzmin = "tzmin="; while (*tzmin) buf[p++] = *tzmin++;
    { int v = tz_minutes_offset; char tmp[8]; if (v < 0) { buf[p++] = '-'; v = -v; } int n = 0; do { tmp[n++] = (char)('0' + v % 10); v /= 10; } while (v); while (n) buf[p++] = tmp[--n]; }
    buf[p++] = '\n';
    const char *pins = "pins="; while (*pins) buf[p++] = *pins++;
    {
        static const char hex[] = "0123456789abcdef";
        uint32_t mask = gui_get_pinned_apps();
        for (int shift = 28; shift >= 0; shift -= 4) buf[p++] = hex[(mask >> shift) & 0xF];
    }
    buf[p++] = '\n';
    const char *dock = "dock="; while (*dock) buf[p++] = *dock++;
    buf[p++] = (char)('0' + wm_dock_edge());
    buf[p++] = '\n';
    const char *sty = "style="; while (*sty) buf[p++] = *sty++;
    buf[p++] = (char)('0' + wm_style());
    buf[p++] = '\n';
    const char *top = "walltop="; while (*top) buf[p++] = *top++;
    for (int i = 5; i >= 0; i--) { int n = (int)((wall_top >> (i * 4)) & 0xF); buf[p++] = (char)(n < 10 ? '0' + n : 'a' + n - 10); }
    buf[p++] = '\n';
    const char *bot = "wallbot="; while (*bot) buf[p++] = *bot++;
    for (int i = 5; i >= 0; i--) { int n = (int)((wall_bot >> (i * 4)) & 0xF); buf[p++] = (char)(n < 10 ? '0' + n : 'a' + n - 10); }
    buf[p++] = '\n';
    int rc = fs_write("etc/desktop.conf", buf, (uint32_t)p);
    if (notify)
        gui_notify(rc == FS_OK ? "Desktop settings saved" : "Could not save desktop settings");
    return rc;
}
static int save_conf(void) { return save_conf_impl(1); }
int settings_save(void) { return save_conf(); }
int settings_apply_custom(int style, int dark, int accent, int wall) {
    theme_dark = dark ? 1 : 0;
    if (accent < 0 || accent >= ACCENT_COUNT) accent = 0;
    accent_idx = accent;
    if (wall < 0 || wall >= UI_WALL_COUNT) wall = 0;
    wall_idx = wall;
    wall_mode = 0;
    if (style < 0 || style >= WM_STYLE_COUNT) style = WM_STYLE_CASPIAN;
    wm_set_style(style);
    wm_set_dock_edge(DOCK_EDGE_BOTTOM);
    apply();
    return save_conf_impl(0);
}
static uint32_t conf_hex(const char *p, const char *nl) {
    uint32_t v = 0;
    for (; p < nl; p++) {
        char c = *p; int nib;
        if (c >= '0' && c <= '9') nib = c - '0';
        else if (c >= 'a' && c <= 'f') nib = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') nib = c - 'A' + 10;
        else continue;
        v = (v << 4) | (uint32_t)nib;
    }
    return v;
}
void settings_load(void) {
    theme_dark = 1;
    accent_idx = 0;
    wall_idx = 0;
    wall_mode = 0;
    wall_top = 0x1A2A4A;
    wall_bot = 0x3A5A8A;
    set_timezone_minutes(210);
    wm_set_style(WM_STYLE_CASPIAN);
    wm_set_dock_edge(DOCK_EDGE_BOTTOM);
    uint32_t sz = 0;
    if (fs_size("etc/desktop.conf", &sz) != 0 || sz == 0 || sz > 300) { apply(); return; }
    char buf[301]; fs_read("etc/desktop.conf", (uint8_t *)buf, sz, NULL); buf[sz] = 0;
    int legacy_tz = 0, has_legacy_tz = 0;
    int precise_tz = 210, has_precise_tz = 0;
    const char *p = buf;
    while (*p) {
        const char *nl = p; while (*nl && *nl != '\n') nl++;
        int len = (int)(nl - p);
        if (len >= 10 && !memcmp(p, "theme=dark", 10)) theme_dark = 1;
        else if (len >= 11 && !memcmp(p, "theme=light", 11)) theme_dark = 0;
        else if (len >= 8 && !memcmp(p, "accent=", 7)) accent_idx = p[7] - '0';
        else if (len >= 6 && !memcmp(p, "wall=", 5)) wall_idx = p[5] - '0';
        else if (len >= 10 && !memcmp(p, "wallmode=", 9)) wall_mode = p[9] - '0';
        else if (len >= 6 && !memcmp(p, "dock=", 5)) wm_set_dock_edge(p[5] - '0');
        else if (len >= 7 && !memcmp(p, "style=", 6)) {
            int s = p[6] - '0';
            if (s < 0 || s >= WM_STYLE_COUNT) s = 0;
            wm_set_style(s);
        }
        else if (len >= 4 && !memcmp(p, "tz=", 3)) {
            int v = 0, neg = 0; const char *q = p + 3;
            if (*q == '-') { neg = 1; q++; }
            while (q < nl && *q >= '0' && *q <= '9') { v = v * 10 + (*q - '0'); q++; }
            legacy_tz = neg ? -v : v;
            has_legacy_tz = 1;
        }
        else if (len >= 7 && !memcmp(p, "tzmin=", 6)) {
            int v = 0, neg = 0; const char *q = p + 6;
            if (*q == '-') { neg = 1; q++; }
            else if (*q == '+') q++;
            while (q < nl && *q >= '0' && *q <= '9') { v = v * 10 + (*q - '0'); q++; }
            precise_tz = neg ? -v : v;
            has_precise_tz = 1;
        }
        else if (len >= 6 && !memcmp(p, "pins=", 5)) {
            uint32_t mask = 0;
            for (const char *q = p + 5; q < nl; q++) {
                char c = *q;
                if (c >= '0' && c <= '9') mask = (mask << 4) | (uint32_t)(c - '0');
                else if (c >= 'a' && c <= 'f') mask = (mask << 4) | (uint32_t)(c - 'a' + 10);
                else if (c >= 'A' && c <= 'F') mask = (mask << 4) | (uint32_t)(c - 'A' + 10);
            }
            gui_set_pinned_apps(mask);
        }
        else if (len >= 14 && !memcmp(p, "walltop=", 8)) wall_top = conf_hex(p + 8, nl);
        else if (len >= 14 && !memcmp(p, "wallbot=", 8)) wall_bot = conf_hex(p + 8, nl);
        if (!*nl) break;
        p = nl + 1;
    }
    if (accent_idx < 0 || accent_idx >= ACCENT_COUNT) accent_idx = 0;
    if (wall_idx < 0 || wall_idx >= UI_WALL_COUNT) wall_idx = 0;
    if (wall_mode != 0 && wall_mode != 1) wall_mode = 0;
    if (has_precise_tz) set_timezone_minutes(precise_tz);
    else if (has_legacy_tz) set_timezone_minutes(legacy_tz * 60);
    apply();
}

/* ------------------------------------------------------------------ */
/* Layout                                                              */
/* ------------------------------------------------------------------ */

#define SIDE_W 168
#define SIDE_ROW 38
#define SIDE_Y 18
static const char *const tabs[5] = { "Appearance", "Wallpaper", "Region", "Accounts", "About" };
static const int tab_icons[5] = { UI_ICON_SETTINGS, UI_ICON_LOGO, UI_ICON_CLOCK, UI_ICON_AVATAR, UI_ICON_ABOUT };

static void set_draw(int id, int x, int y, int w, int h) {
    (void)id;
    const ui_theme_t *t = ui_theme();
    int px = x + SIDE_W;
    int pw = w - SIDE_W;

    /* sidebar */
    console_rect(x, y, SIDE_W, h, t->content2);
    console_rect(x + SIDE_W - 1, y, 1, h, t->border);
    ui_text(x + 18, y + 13, "SETTINGS", t->text_mute, 1);
    for (int i = 0; i < 5; i++) {
        int ry = y + SIDE_Y + 14 + i * SIDE_ROW;
        int rx = x + 10, rw = SIDE_W - 20, rh = 32;
        int hov = ui_hover(rx, ry, rw, rh);
        int sel = (i == tab);
        if (sel) {
            console_round(rx, ry, rw, rh, 9, t->accent_soft);
            console_round_border(rx, ry, rw, rh, 9, 1, t->accent, 120);
            console_round(rx, ry + 8, 3, 16, 2, t->accent);
        } else if (hov) {
            console_round(rx, ry, rw, rh, 9, t->surface2);
        }
        ui_icon(tab_icons[i], rx + 10, ry + 6, 20);
        ui_text(rx + 38, ry + 11, tabs[i], sel ? t->text : (hov ? t->text_dim : t->text_dim), 1);
    }
    ui_text(x + 18, y + h - 24, "CaspianOS v1", t->text_mute, 1);

    /* content background */
    console_rect(px, y, pw, h, t->content);
    int cx = px + 22, cy = y + 18;
    int cw = pw - 44;

    if (tab == 0) {
        ui_text(cx, cy, "Appearance", t->text, 3);
        ui_text(cx, cy + 34, "Choose how CaspianOS looks. Changes apply instantly.", t->text_dim, 1);
        ui_separator(cx, cy + 52, cw);

        ui_text(cx, cy + 68, "THEME", t->text_mute, 1);
        int bw = (cw - 12) / 2, bh = 66;
        int by = cy + 86;
        for (int i = 0; i < 2; i++) {
            int bx = cx + i * (bw + 12);
            int sel = (i == 0) ? theme_dark : !theme_dark;
            int hov = ui_hover(bx, by, bw, bh);
            int st = sel ? (hov ? 3 : 2) : (hov ? 1 : 0);
            ui_tile(bx, by, bw, bh, 12, st);
            /* mini preview */
            int pvx = bx + 12, pvy = by + 12, pvw = 56, pvh = 42;
            uint32_t pvbg = i == 0 ? 0x0E1626 : 0xF2F5FA;
            uint32_t pvpanel = i == 0 ? 0x1E2D47 : 0xFFFFFF;
            uint32_t pvaccent = accents[accent_idx];
            console_shadow(pvx, pvy, pvw, pvh, 5, 2, 4, i == 0 ? 90 : 40);
            console_round(pvx, pvy, pvw, pvh, 5, pvbg);
            console_round_border(pvx, pvy, pvw, pvh, 5, 1, i == 0 ? 0x31476A : 0xC3CEE0, 255);
            console_round(pvx, pvy, pvw, 9, 5, pvpanel);
            console_round(pvx + 6, pvy + 14, 28, 18, 3, pvpanel);
            console_round_border(pvx + 6, pvy + 14, 28, 18, 3, 1, i == 0 ? 0x31476A : 0xDCE2EE, 255);
            console_round(pvx + 10, pvy + 18, 20, 3, 1, i == 0 ? 0xA3B5CE : 0x4C5D78);
            console_round(pvx + 10, pvy + 24, 12, 2, 1, i == 0 ? 0x6C82A0 : 0x7D8CA5);
            console_round(pvx + 38, pvy + 30, 12, 7, 3, pvaccent);
            ui_text(bx + 82, by + 15, i == 0 ? "Dark" : "Light", t->text, 2);
            ui_text(bx + 82, by + 39, i == 0 ? "Deep navy surfaces" : "Bright and airy", t->text_mute, 1);
            if (sel) console_circle(bx + bw - 16, by + 16, 5, t->accent);
        }

        ui_text(cx, cy + 168, "ACCENT COLOR", t->text_mute, 1);
        int sw = 40, sh = 40, sg = 10;
        int sy = cy + 186;
        for (int i = 0; i < ACCENT_COUNT; i++) {
            int bx = cx + i * (sw + sg);
            int sel = (i == accent_idx);
            int hov = ui_hover(bx, sy, sw, sh);
            if (hov && !sel) console_circle_alpha(bx + sw / 2, sy + sh / 2, 22, t->text, 18);
            console_circle_alpha(bx + sw / 2, sy + sh / 2 + 1, 16, 0x000000, t->dark ? 90 : 40);
            console_circle(bx + sw / 2, sy + sh / 2, 15, accents[i]);
            console_circle_alpha(bx + sw / 2 - 4, sy + sh / 2 - 4, 8, 0xFFFFFF, 50);
            if (sel) {
                console_ring(bx + sw / 2, sy + sh / 2, 19, 2, accents[i]);
                ui_check(bx + sw / 2, sy + sh / 2, ui_lum(accents[i]) > 168 ? 0x0E1626 : 0xFFFFFF);
            }
        }
        ui_text(cx, sy + 52, accent_names[accent_idx < ACCENT_COUNT ? accent_idx : 0], t->accent_hi, 1);

        /* current accent preview card */
        int py = sy + 74;
        if (py + 96 < y + h) {
            ui_card(cx, py, cw, 96, 12);
            ui_text(cx + 14, py + 12, "PREVIEW", t->text_mute, 1);
            int b1x = cx + 14, b2x = cx + 116, b3x = cx + 218, byy = py + 34;
            ui_button(b1x, byy, 92, 34, "Primary", UI_BTN_PRIMARY, 0);
            ui_button(b2x, byy, 92, 34, "Normal", UI_BTN_NORMAL, 0);
            ui_button(b3x, byy, 92, 34, "Hover", UI_BTN_NORMAL, 0);
            if (b3x + 168 < cx + cw) {
                ui_button(b3x + 102, byy, 92, 34, "Danger", UI_BTN_DANGER, 0);
            }
            console_round(cx + 14, py + 78, cw - 28, 4, 2, t->surface3);
            console_round(cx + 14, py + 78, (cw - 28) * 62 / 100, 4, 2, t->accent);
        }
        int dock_y = py + 116;
        if (dock_y + 32 < y + h) {
            ui_text(cx, dock_y - 18, "DOCK POSITION", t->text_mute, 1);
            int dock_bw = (cw - 16) / 3;
            const char *dock_labels[DOCK_EDGE_COUNT] = { "Bottom", "Left", "Right" };
            for (int edge = 0; edge < DOCK_EDGE_COUNT; edge++) {
                int bx = cx + edge * (dock_bw + 8);
                ui_button(bx, dock_y, dock_bw, 30, dock_labels[edge],
                          wm_dock_edge() == edge ? UI_BTN_PRIMARY : UI_BTN_NORMAL,
                          ui_hover(bx, dock_y, dock_bw, 30));
            }
            int style_y = dock_y + 50;
            ui_text(cx, style_y - 14, "DESKTOP STYLE", t->text_mute, 1);
            int style_bw = (cw - 16) / 3;
            const char *style_labels[WM_STYLE_COUNT] = { "Caspian", "macOS", "Windows 10" };
            for (int s = 0; s < WM_STYLE_COUNT; s++) {
                int bx = cx + s * (style_bw + 8);
                ui_button(bx, style_y, style_bw, 30, style_labels[s],
                          wm_style() == s ? UI_BTN_PRIMARY : UI_BTN_NORMAL,
                          ui_hover(bx, style_y, style_bw, 30));
            }
        }
    } else if (tab == 1) {
        ui_text(cx, cy, "Wallpaper", t->text, 3);
        ui_text(cx, cy + 34, "Pick a preset or build your own gradient.", t->text_dim, 1);
        ui_separator(cx, cy + 52, cw);

        ui_text(cx, cy + 66, "PRESETS", t->text_mute, 1);
        int tw = UI_THUMB_W, th = UI_THUMB_H, gap = 8;
        int cols = (cw + gap) / (tw + gap);
        if (cols > 4) cols = 4;
        if (cols < 2) cols = 2;
        int total = cols * tw + (cols - 1) * gap;
        int x0 = cx + (cw - total) / 2;
        int y0 = cy + 84;
        int cell_h = th + 22;
        for (int i = 0; i < UI_WALL_COUNT; i++) {
            int col = i % cols, row = i / cols;
            int bx = x0 + col * (tw + gap);
            int by = y0 + row * cell_h;
            int sel = (wall_mode == 0 && wall_idx == i);
            int hov = ui_hover(bx, by, tw, th + 18);
            console_shadow(bx, by, tw, th, 8, 2, 6, t->dark ? 80 : 35);
            console_round(bx, by, tw, th, 8, t->surface2);
            const uint32_t *thp = ui_wall_thumb(i);
            console_blit_round(bx, by, tw, th, 8, thp, UI_THUMB_W);
            console_round_border(bx, by, tw, th, 8, sel ? 2 : 1, sel ? t->accent : (hov ? t->border2 : t->border), 255);
            ui_text_fit_c(bx + tw / 2, by + th + 6, tw + gap - 4, ui_wall_name(i), sel ? t->accent_hi : (hov ? t->text : t->text_dim), 1);
            if (sel) console_circle(bx + tw - 10, by + 10, 5, t->accent), ui_check(bx + tw - 10, by + 10, t->on_accent);
        }

        int gy = y0 + ((UI_WALL_COUNT + cols - 1) / cols) * cell_h + 6;
        ui_separator(cx, gy, cw);
        ui_text(cx, gy + 12, "CUSTOM GRADIENT", t->text_mute, 1);
        int fy = gy + 30;
        int flw = 118, flh = 34;
        ui_text(cx, fy + 10, "Top color", t->text_dim, 1);
        int fx1 = cx + 84;
        ui_inset(fx1, fy, flw, flh, 9, editing == 1);
        if (editing == 1) {
            ui_text(fx1 + 12, fy + 9, hex_top, t->text, 2);
        } else {
            char hx[8]; int_to_hex(wall_top, hx);
            ui_text(fx1 + 12, fy + 9, hx, t->text_dim, 2);
        }
        console_round(fx1 + flw + 8, fy + 7, 20, 20, 6, wall_top);
        console_round_border(fx1 + flw + 8, fy + 7, 20, 20, 6, 1, t->border2, 255);

        int fy2 = fy + 42;
        ui_text(cx, fy2 + 10, "Bottom", t->text_dim, 1);
        ui_inset(fx1, fy2, flw, flh, 9, editing == 2);
        if (editing == 2) {
            ui_text(fx1 + 12, fy2 + 9, hex_bot, t->text, 2);
        } else {
            char hx[8]; int_to_hex(wall_bot, hx);
            ui_text(fx1 + 12, fy2 + 9, hx, t->text_dim, 2);
        }
        console_round(fx1 + flw + 8, fy2 + 7, 20, 20, 6, wall_bot);
        console_round_border(fx1 + flw + 8, fy2 + 7, 20, 20, 6, 1, t->border2, 255);

        ui_button(fx1 + flw + 40, fy + 42, 118, 34, "Apply", UI_BTN_PRIMARY, ui_hover(fx1 + flw + 40, fy + 42, 118, 34));
        ui_button(cx, fy + 92, cw, 38, "Use this gradient", UI_BTN_NORMAL, ui_hover(cx, fy + 92, cw, 38));
        if (wall_mode == 1) ui_text_c(cx + cw / 2, fy + 140, "Custom gradient is active", t->accent_hi, 1);
    } else if (tab == 2) {
        ui_text(cx, cy, "Region", t->text, 3);
        ui_text(cx, cy + 34, "Timezone used by the desktop, clock and Calendar.", t->text_dim, 1);
        ui_separator(cx, cy + 52, cw);

        ui_card(cx, cy + 70, cw, 128, 12);
        ui_text(cx + 16, cy + 84, "TIMEZONE OFFSET", t->text_mute, 1);
        char tzb[12]; ui_timezone_str(tzb);
        int mxp = cx + cw / 2;
        ui_button(mxp - 112, cy + 108, 44, 40, "-", UI_BTN_NORMAL, ui_hover(mxp - 112, cy + 108, 44, 40));
        ui_inset(mxp - 56, cy + 108, 112, 40, 10, 0);
        ui_text_c(mxp, cy + 119, tzb, t->text, 2);
        ui_button(mxp + 68, cy + 108, 44, 40, "+", UI_BTN_NORMAL, ui_hover(mxp + 68, cy + 108, 44, 40));
        ui_text_c(mxp, cy + 160, "Use -30m / +30m to adjust local time.", t->text_mute, 1);

        ui_card(cx, cy + 212, cw, 112, 12);
        ui_text(cx + 16, cy + 226, "CURRENT LOCAL TIME", t->text_mute, 1);
        char ts[16]; ui_time_str(ts, 1);
        ui_text_c(mxp, cy + 246, ts, t->text, 3);
        char ds[48]; ui_date_long(ds);
        ui_text_c(mxp, cy + 280, ds, t->text_dim, 1);
        ui_text_c(mxp, cy + 298, "RTC is kept in UTC; offset applies at display time.", t->text_mute, 1);
    } else if (tab == 3) {
        ui_text(cx, cy, "Accounts", t->text, 3);
        ui_text(cx, cy + 34, "Local accounts on this machine.", t->text_dim, 1);
        ui_separator(cx, cy + 52, cw);

        ui_text(cx, cy + 66, "EXISTING USERS", t->text_mute, 1);
        int nu = user_count(); if (nu > 6) nu = 6;
        for (int i = 0; i < nu; i++) {
            int ry = cy + 84 + i * 46;
            ui_card(cx, ry, cw, 40, 10);
            ui_avatar(cx + 24, ry + 20, 13, user_name_at(i), 0);
            ui_text(cx + 46, ry + 14, user_name_at(i), t->text, 2);
            if (i == 0 && nu > 0) ui_text_r(cx + cw - 14, ry + 16, "administrator", t->text_mute, 1);
        }
        int ay = cy + 84 + nu * 46 + 8;
        ui_separator(cx, ay, cw);
        ui_text(cx, ay + 12, "ADD USER", t->text_mute, 1);
        ui_inset(cx, ay + 30, cw - 98, 36, 9, editing == 3);
        if (editing == 3 || nuf_name[0]) ui_text(cx + 12, ay + 41, nuf_name, t->text, 2);
        else ui_text(cx + 12, ay + 41, "Username", t->text_mute, 1);
        ui_button(cx + cw - 88, ay + 30, 88, 36, "Add", UI_BTN_PRIMARY, ui_hover(cx + cw - 88, ay + 30, 88, 36));
        ui_text(cx, ay + 78, "New users start with no password; set one from the terminal.", t->text_mute, 1);
    } else {
        ui_text(cx, cy, "About", t->text, 3);
        ui_separator(cx, cy + 34, cw);
        ui_logo(cx + 34, cy + 78, 24);
        ui_text(cx + 72, cy + 56, "CaspianOS", t->text, 3);
        ui_text(cx + 74, cy + 86, "Version 1  -  x86_64", t->text_dim, 1);
        int by = cy + 126;
        ui_card(cx, by, cw, 44, 10);
        ui_text(cx + 14, by + 10, "KERNEL", t->accent_hi, 1);
        ui_text(cx + 14, by + 24, "Caspian Kernel - Limine boot - freestanding C11", t->text_dim, 1);
        ui_card(cx, by + 52, cw, 44, 10);
        ui_text(cx + 14, by + 62, "DESKTOP", t->accent_hi, 1);
        ui_text(cx + 14, by + 76, "Caspian Desktop - Caspian WM - CaspianFS", t->text_dim, 1);
        ui_card(cx, by + 104, cw, 44, 10);
        ui_text(cx + 14, by + 114, "PACKAGES", t->accent_hi, 1);
        ui_text(cx + 14, by + 128, "cpk-get package manager + caspian-sh", t->text_dim, 1);
        ui_text(cx, by + 166, "Settings are saved to etc/desktop.conf", t->text_mute, 1);
    }
}

static void set_click(int id, int lx, int ly) {
    /* sidebar */
    if (lx < SIDE_W) {
        for (int i = 0; i < 5; i++) {
            int ry = SIDE_Y + 14 + i * SIDE_ROW;
            if (ly >= ry && ly < ry + 32) { tab = i; editing = 0; return; }
        }
        return;
    }
    int px = lx - SIDE_W;
    int ww = 660, wh = 520;
    wm_rect(id, 0, 0, &ww, &wh);
    int cx = 22, cw = (ww - 2 - SIDE_W) - 44;
    if (tab == 0) {
        int cy = 18;
        int bw = (cw - 12) / 2, by = cy + 86;
        if (ly >= by && ly < by + 66) {
            if (px >= cx && px < cx + bw) { theme_dark = 1; apply(); save_conf(); editing = 0; return; }
            if (px >= cx + bw + 12 && px < cx + 2 * bw + 12) { theme_dark = 0; apply(); save_conf(); editing = 0; return; }
        }
        int sw = 40, sh = 40, sg = 10, sy = cy + 186;
        if (ly >= sy && ly < sy + sh) {
            for (int i = 0; i < ACCENT_COUNT; i++) {
                int bx = cx + i * (sw + sg);
                if (px >= bx && px < bx + sw) { accent_idx = i; apply(); save_conf(); editing = 0; return; }
            }
        }
        int dock_y = sy + 74 + 116;
        if (ly >= dock_y && ly < dock_y + 30) {
            int dock_bw = (cw - 16) / 3;
            for (int edge = 0; edge < DOCK_EDGE_COUNT; edge++) {
                int bx = cx + edge * (dock_bw + 8);
                if (px >= bx && px < bx + dock_bw) {
                    wm_set_dock_edge(edge);
                    save_conf();
                    editing = 0;
                    return;
                }
            }
        }
        int style_y = dock_y + 50;
        if (ly >= style_y && ly < style_y + 30) {
            int style_bw = (cw - 16) / 3;
            for (int s = 0; s < WM_STYLE_COUNT; s++) {
                int bx = cx + s * (style_bw + 8);
                if (px >= bx && px < bx + style_bw) {
                    wm_set_style(s);
                    apply();
                    save_conf();
                    editing = 0;
                    return;
                }
            }
        }
    } else if (tab == 1) {
        int cy = 18;
        int gap = 8, tw = UI_THUMB_W, th = UI_THUMB_H, cell_h = th + 22;
        int cols = (cw + gap) / (tw + gap); if (cols > 4) cols = 4; if (cols < 2) cols = 2;
        int total = cols * tw + (cols - 1) * gap;
        int x0 = cx + (cw - total) / 2, y0 = cy + 84;
        for (int i = 0; i < UI_WALL_COUNT; i++) {
            int col = i % cols, row = i / cols;
            int bx = x0 + col * (tw + gap), by = y0 + row * cell_h;
            if (px >= bx && px < bx + tw && ly >= by && ly < by + th + 18) {
                wall_mode = 0; wall_idx = i; editing = 0; apply(); save_conf(); return;
            }
        }
        int gy = y0 + ((UI_WALL_COUNT + cols - 1) / cols) * cell_h + 6;
        int fy = gy + 30, flw = 118, flh = 34, fx1 = cx + 84;
        int fy2 = fy + 42;
        if (ly >= fy && ly < fy + flh && px >= fx1 && px < fx1 + flw) {
            editing = 1; int_to_hex(wall_top, hex_top);
            if (hex_top[0] == '#') { int i = 0; while (hex_top[i + 1]) { hex_top[i] = hex_top[i + 1]; i++; } hex_top[i] = 0; }
            return;
        }
        if (ly >= fy2 && ly < fy2 + flh && px >= fx1 && px < fx1 + flw) {
            editing = 2; int_to_hex(wall_bot, hex_bot);
            if (hex_bot[0] == '#') { int i = 0; while (hex_bot[i + 1]) { hex_bot[i] = hex_bot[i + 1]; i++; } hex_bot[i] = 0; }
            return;
        }
        if (ly >= fy + 42 && ly < fy + 76 && px >= fx1 + flw + 40 && px < fx1 + flw + 158) {
            uint32_t t1, b1;
            int ok1 = parse_hex(hex_top, &t1), ok2 = parse_hex(hex_bot, &b1);
            if (ok1 && ok2) {
                wall_top = t1; wall_bot = b1; wall_mode = 1;
                int_to_hex(t1, hex_top); int_to_hex(b1, hex_bot);
                apply(); save_conf();
            }
            editing = 0; return;
        }
        if (ly >= fy + 92 && ly < fy + 130) {
            uint32_t t1, b1;
            int ok1 = parse_hex(hex_top, &t1), ok2 = parse_hex(hex_bot, &b1);
            if (ok1 && ok2) {
                wall_top = t1; wall_bot = b1; wall_mode = 1;
                int_to_hex(t1, hex_top); int_to_hex(b1, hex_bot);
                apply(); save_conf();
            }
            editing = 0; return;
        }
    } else if (tab == 2) {
        int cy = 18, mxp = cx + cw / 2;
        if (ly >= cy + 108 && ly < cy + 148) {
            if (px >= mxp - 112 && px < mxp - 68) { set_timezone_minutes(tz_minutes_offset - 30); apply(); save_conf(); return; }
            if (px >= mxp + 68 && px < mxp + 112) { set_timezone_minutes(tz_minutes_offset + 30); apply(); save_conf(); return; }
        }
    } else if (tab == 3) {
        int cy = 18;
        int nu = user_count(); if (nu > 6) nu = 6;
        int ay = cy + 84 + nu * 46 + 8;
        if (ly >= ay + 30 && ly < ay + 66) {
            if (px >= cx && px < cx + cw - 98) { editing = 3; nuf_name[0] = 0; nuf_len = 0; return; }
            if (px >= cx + cw - 88 && px < cx + cw) {
                if (nuf_name[0]) {
                    extern void user_add(const char *name, const char *pw);
                    user_add(nuf_name, "");
                    nuf_name[0] = 0; nuf_len = 0; editing = 0;
                }
                return;
            }
        }
    }
    editing = 0;
}
static void set_key(int id, int k) {
    (void)id;
    if (!editing) return;
    if (k == '\n') {
        if (editing == 1 || editing == 2) {
            uint32_t t1, b1;
            int ok1 = parse_hex(hex_top, &t1), ok2 = parse_hex(hex_bot, &b1);
            if (ok1 && ok2) {
                wall_top = t1; wall_bot = b1; wall_mode = 1;
                int_to_hex(t1, hex_top); int_to_hex(b1, hex_bot);
                apply(); save_conf();
            } else int_to_hex(wall_top, hex_top), int_to_hex(wall_bot, hex_bot);
        }
        editing = 0; return;
    }
    if (k == 27) { editing = 0; return; }
    char *buf = (editing == 1) ? hex_top : (editing == 2) ? hex_bot : nuf_name;
    int len = (int)strlen(buf);
    if (k == '\b') { if (len > 0) buf[len - 1] = 0; return; }
    if (editing == 3) {
        if (k >= 32 && k < 127 && len < 30) { buf[len] = (char)k; buf[len + 1] = 0; nuf_len = len + 1; }
        return;
    }
    if (len >= 6) return;
    char c = (char)k;
    if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F')) {
        buf[len] = c; buf[len + 1] = 0;
    }
}
int setwin_open(void) {
    if (set_id >= 0 && wm_is_open_as(set_id, "Settings")) { wm_focus(set_id); return set_id; }
    set_id = -1;
    int_to_hex(wall_top, hex_top);
    int_to_hex(wall_bot, hex_bot);
    editing = 0;
    set_id = wm_open("Settings", 70, 28, 660, 520, set_draw, set_key, set_click);
    wm_set_icon(set_id, UI_ICON_SETTINGS);
    return set_id;
}
