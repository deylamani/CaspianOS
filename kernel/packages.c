#include <stdint.h>
#include "packages.h"
#include "ui.h"
#include "wm.h"
#include "console.h"
#include "kstring.h"
#include "keyboard.h"
#include "pit.h"
#include "cpk.h"

#define PK_MAX 32
#define PK_TOOL 48
#define PK_STATUS 26
#define PK_ROW_H 62
#define PK_PAD 12

typedef struct {
    char name[32];
    char ver[16];
    char desc[72];
    int installed;
} pk_entry_t;

static int pk_id = -1;
static pk_entry_t pk_list[PK_MAX];
static int pk_cnt;
static int pk_sel, pk_top;
static char pk_msg[96];
static uint64_t pk_msg_until;
static char pk_filter[32];
static int pk_filter_len;

static void pk_set_msg(const char *m) {
    int i = 0; while (m[i] && i < (int)sizeof(pk_msg) - 1) { pk_msg[i] = m[i]; i++; }
    pk_msg[i] = 0;
    pk_msg_until = pit_ticks() + 300;
}

static void pk_append(char *b, int *p, const char *s) {
    while (*s && *p < 94) b[(*p)++] = *s++;
    b[*p] = 0;
}

static int pk_vis_rows(int h) {
    int n = (h - PK_TOOL - PK_STATUS - PK_PAD * 2) / PK_ROW_H;
    if (n < 1) n = 1;
    return n;
}

static int pk_max_top(int h) {
    int m = pk_cnt - pk_vis_rows(h);
    return m < 0 ? 0 : m;
}

static int pk_case_contains(const char *text, const char *needle) {
    if (!needle[0]) return 1;
    for (; *text; text++) {
        const char *a = text;
        const char *b = needle;
        while (*a && *b) {
            char ac = *a, bc = *b;
            if (ac >= 'A' && ac <= 'Z') ac = (char)(ac - 'A' + 'a');
            if (bc >= 'A' && bc <= 'Z') bc = (char)(bc - 'A' + 'a');
            if (ac != bc) break;
            a++; b++;
        }
        if (!*b) return 1;
    }
    return 0;
}

static void pk_refresh(void) {
    char keep[32]; keep[0] = 0;
    if (pk_sel >= 0 && pk_sel < pk_cnt) {
        int i = 0; while (pk_list[pk_sel].name[i] && i < 31) { keep[i] = pk_list[pk_sel].name[i]; i++; }
        keep[i] = 0;
    }
    pk_cnt = 0;
    int n = cpk_repo_count();
    for (int i = 0; i < n && pk_cnt < PK_MAX; i++) {
        pk_entry_t *e = &pk_list[pk_cnt];
        e->name[0] = 0; e->ver[0] = 0; e->desc[0] = 0;
        if (!cpk_repo_info(i, e->name, sizeof(e->name), e->ver, sizeof(e->ver),
                           e->desc, sizeof(e->desc))) continue;
        if (!e->name[0]) continue;
        e->installed = cpk_is_installed(e->name);
        pk_cnt++;
    }
    for (int i = 0; i < pk_cnt; i++) {
        for (int j = i + 1; j < pk_cnt; j++) {
            if (strcmp(pk_list[i].name, pk_list[j].name) > 0) {
                pk_entry_t t = pk_list[i]; pk_list[i] = pk_list[j]; pk_list[j] = t;
            }
        }
    }
    if (pk_filter_len > 0) {
        int out = 0;
        for (int i = 0; i < pk_cnt; i++) {
            if (pk_case_contains(pk_list[i].name, pk_filter) ||
                pk_case_contains(pk_list[i].desc, pk_filter)) {
                if (out != i) pk_list[out] = pk_list[i];
                out++;
            }
        }
        pk_cnt = out;
    }
    pk_sel = 0;
    if (keep[0]) {
        for (int i = 0; i < pk_cnt; i++)
            if (!strcmp(pk_list[i].name, keep)) { pk_sel = i; break; }
    }
    pk_top = 0;
}

static void pk_update_flags(void) {
    for (int i = 0; i < pk_cnt; i++)
        pk_list[i].installed = cpk_is_installed(pk_list[i].name);
}

static void pk_toggle(int i) {
    if (i < 0 || i >= pk_cnt) return;
    pk_entry_t *e = &pk_list[i];
    char msg[96]; int p = 0; msg[0] = 0;
    if (e->installed) {
        char nm[32]; int q = 0; while (e->name[q] && q < 31) { nm[q] = e->name[q]; q++; } nm[q] = 0;
        cpk_remove(nm);
        pk_update_flags();
        if (!cpk_is_installed(nm)) {
            pk_append(msg, &p, "Removed ");
            pk_append(msg, &p, nm);
        } else {
            pk_append(msg, &p, "Could not remove ");
            pk_append(msg, &p, nm);
        }
    } else {
        char nm[32]; int q = 0; while (e->name[q] && q < 31) { nm[q] = e->name[q]; q++; } nm[q] = 0;
        int rc = cpk_install(nm);
        pk_update_flags();
        if (rc == 0) {
            pk_append(msg, &p, "Installed ");
            pk_append(msg, &p, nm);
            if (e->ver[0]) { pk_append(msg, &p, " "); pk_append(msg, &p, e->ver); }
        } else {
            pk_append(msg, &p, "Failed to install ");
            pk_append(msg, &p, nm);
        }
    }
    pk_set_msg(msg);
}

static void pk_draw(int id, int x, int y, int w, int h) {
    (void)id;
    const ui_theme_t *t = ui_theme();

    /* toolbar */
    console_rect(x, y, w, PK_TOOL, t->content2);
    console_rect(x, y + PK_TOOL - 1, w, 1, t->border);
    ui_button(x + 14, y + 9, 84, 30, "Refresh", UI_BTN_SOFT, ui_hover(x + 14, y + 9, 84, 30));
    ui_button(x + 104, y + 9, 88, 30, "Update All", UI_BTN_SOFT, ui_hover(x + 104, y + 9, 88, 30));
    ui_text(x + 208, y + 16, "Package Center", t->text, 2);
    int search_x = x + w - 220;
    ui_inset(search_x, y + 9, 104, 30, 8, 0);
    if (pk_filter_len) ui_text_fit(search_x + 8, y + 16, 88, pk_filter, t->text, 1);
    else ui_text(search_x + 8, y + 16, "Type to search", t->text_mute, 1);

    /* rows */
    int rx = x + 14, rw = w - 28;
    if (pk_cnt == 0) {
        int cx = x + w / 2, cy = y + PK_TOOL + (h - PK_TOOL - PK_STATUS) / 2;
        ui_icon_c(UI_ICON_PACKAGES, cx, cy - 46, 64);
        ui_text_c(cx, cy + 8, "No packages in the repository", t->text, 2);
        ui_text_c(cx, cy + 38, "Copy .cpk package files into the root of CaspianFS", t->text_dim, 1);
        ui_text_c(cx, cy + 56, "then click Refresh or press R", t->text_mute, 1);
    } else {
        int vis = pk_vis_rows(h);
        for (int r = 0; r < vis; r++) {
            int i = pk_top + r;
            if (i >= pk_cnt) break;
            pk_entry_t *e = &pk_list[i];
            int ry = y + PK_TOOL + PK_PAD + r * PK_ROW_H;
            int sel = (i == pk_sel);
            int hov = ui_hover(rx, ry, rw, 56);
            uint32_t fill = sel ? t->accent_soft : (hov ? t->surface2 : t->surface);
            console_round(rx, ry, rw, 56, 12, fill);
            console_round_border(rx, ry, rw, 56, 12, 1, sel ? t->accent : t->border, 255);

            /* icon */
            ui_icon(UI_ICON_PACKAGES, rx + 14, ry + 16, 24);

            /* name + version + state */
            int nx = rx + 52;
            ui_text(nx, ry + 9, e->name, t->text, 2);
            int nw = ui_text_w(e->name, 2);
            int mx = nx + nw + 10;
            if (e->ver[0]) {
                char vb[24]; int p = 0;
                vb[p++] = 'v';
                for (int k = 0; e->ver[k] && p < 22; k++) vb[p++] = e->ver[k];
                vb[p] = 0;
                ui_text(mx, ry + 13, vb, t->accent_hi, 1);
                mx += ui_text_w(vb, 1) + 10;
            }
            if (e->installed) ui_text(mx, ry + 13, "Installed", t->success_text, 1);

            int bx = rx + rw - 10 - 90;
            if (e->desc[0]) ui_text_fit(nx, ry + 32, bx - nx - 12, e->desc, t->text_dim, 1);
            else ui_text_fit(nx, ry + 32, bx - nx - 12, "No description", t->text_mute, 1);

            /* action button */
            int by = ry + 13;
            ui_button(bx, by, 90, 30, e->installed ? "Remove" : "Install",
                      e->installed ? UI_BTN_NORMAL : UI_BTN_PRIMARY,
                      ui_hover(bx, by, 90, 30));
        }

        /* scrollbar */
        int mt = pk_max_top(h);
        if (mt > 0) {
            int area_y = y + PK_TOOL + PK_PAD;
            int area_h = vis * PK_ROW_H - (PK_ROW_H - 56);
            int sx = x + w - 9;
            console_round(sx, area_y, 4, area_h, 2, t->well);
            int th = area_h * vis / pk_cnt;
            if (th < 24) th = 24;
            int ty = area_y + (area_h - th) * pk_top / mt;
            console_round(sx, ty, 4, th, 2, t->border2);
        }
    }

    /* status bar */
    int sy = y + h - PK_STATUS;
    console_rect(x, sy, w, PK_STATUS, t->content2);
    console_rect(x, sy, w, 1, t->border);
    if (pk_msg[0] && pit_ticks() < pk_msg_until) {
        ui_text_fit(x + 14, sy + 9, w - 28, pk_msg, t->success_text, 1);
    } else {
        char sb[96]; int p = 0; sb[0] = 0;
        int inst = 0; for (int i = 0; i < pk_cnt; i++) if (pk_list[i].installed) inst++;
        char nb[12]; int n = ui_itoa(pk_cnt, nb);
        for (int i = 0; i < n; i++) sb[p++] = nb[i];
        pk_append(sb, &p, " available  |  ");
        n = ui_itoa(inst, nb);
        for (int i = 0; i < n; i++) sb[p++] = nb[i];
        pk_append(sb, &p, " installed");
        ui_text(x + 14, sy + 9, sb, t->text_dim, 1);
        ui_text_r(x + w - 14, sy + 9, "Wheel or Up/Down to browse", t->text_mute, 1);
    }
}

static void pk_click(int id, int lx, int ly) {
    int wx, wy, ww, wh;
    if (!wm_rect(pk_id, &wx, &wy, &ww, &wh)) { (void)id; return; }
    int w = ww - 2, h = wh - WM_TITLE_H - 1;
    if (ly < PK_TOOL) {
        if (lx >= 14 && lx < 98 && ly >= 9 && ly < 39) {
            pk_refresh();
            pk_set_msg("Repository refreshed");
        }
        if (lx >= 104 && lx < 192 && ly >= 9 && ly < 39) {
            int rc = cpk_update();
            pk_refresh();
            if (rc < 0) pk_set_msg("Some package updates failed");
            else if (rc == 0) pk_set_msg("All packages are up to date");
            else {
                char msg[48] = "Updated ";
                int n = ui_itoa(rc, msg + 8);
                int p = 8 + n;
                pk_append(msg, &p, " package(s)");
                pk_set_msg(msg);
            }
        }
        return;
    }
    int rw = w - 28;
    int vis = pk_vis_rows(h);
    for (int r = 0; r < vis; r++) {
        int i = pk_top + r;
        if (i >= pk_cnt) break;
        int ry = PK_TOOL + PK_PAD + r * PK_ROW_H;
        if (ly < ry || ly >= ry + 56) continue;
        pk_sel = i;
        int bx = 14 + rw - 10 - 90, by = ry + 13;
        if (lx >= bx && lx < bx + 90 && ly >= by && ly < by + 30) pk_toggle(i);
        return;
    }
}

static void pk_key(int id, int k) {
    (void)id;
    int h = 445;
    { int wx, wy, ww, wh; if (wm_rect(pk_id, &wx, &wy, &ww, &wh)) h = wh - WM_TITLE_H - 1; }
    int vis = pk_vis_rows(h);
    if (k == 27) { pk_filter_len = 0; pk_filter[0] = 0; pk_refresh(); return; }
    else if (k == 8 || k == 127) {
        if (pk_filter_len > 0) pk_filter[--pk_filter_len] = 0;
        pk_refresh();
        return;
    }
    else if (k == 'r' || k == 'R') {
        pk_refresh();
        pk_set_msg("Repository refreshed");
        return;
    }
    else if (k >= 32 && k <= 126) {
        if (pk_filter_len < 31) {
            pk_filter[pk_filter_len++] = (char)k;
            pk_filter[pk_filter_len] = 0;
            pk_refresh();
        }
        return;
    }
    if (k == KEY_UP) { if (pk_sel > 0) pk_sel--; }
    else if (k == KEY_DOWN) { if (pk_sel < pk_cnt - 1) pk_sel++; }
    else if (k == KEY_PGUP) { pk_sel -= vis; if (pk_sel < 0) pk_sel = 0; }
    else if (k == KEY_PGDN) { pk_sel += vis; if (pk_sel > pk_cnt - 1) pk_sel = pk_cnt - 1; }
    else if (k == KEY_HOME) pk_sel = 0;
    else if (k == KEY_END) pk_sel = pk_cnt > 0 ? pk_cnt - 1 : 0;
    else if (k == '\n' || k == ' ') { pk_toggle(pk_sel); return; }
    if (pk_sel < pk_top) pk_top = pk_sel;
    if (pk_sel >= pk_top + vis) pk_top = pk_sel - vis + 1;
    if (pk_top < 0) pk_top = 0;
    if (pk_top > pk_max_top(h)) pk_top = pk_max_top(h);
}

void packages_scroll(int d) {
    if (pk_id < 0 || !wm_is_open_as(pk_id, "Package Center")) return;
    int wx, wy, ww, wh, h = 445;
    if (wm_rect(pk_id, &wx, &wy, &ww, &wh)) h = wh - WM_TITLE_H - 1;
    pk_top -= d;
    if (pk_top < 0) pk_top = 0;
    if (pk_top > pk_max_top(h)) pk_top = pk_max_top(h);
}

int packages_id(void) { return pk_id; }

int packages_open(void) {
    if (pk_id >= 0 && wm_is_open_as(pk_id, "Package Center")) { wm_focus(pk_id); return pk_id; }
    pk_id = -1;
    pk_sel = 0; pk_top = 0; pk_msg[0] = 0;
    pk_filter_len = 0; pk_filter[0] = 0;
    pk_refresh();
    pk_id = wm_open("Package Center", 310, 110, 660, 540, pk_draw, pk_key, pk_click);
    wm_set_icon(pk_id, UI_ICON_PACKAGES);
    return pk_id;
}
