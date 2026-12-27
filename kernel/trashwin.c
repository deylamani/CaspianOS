#include <stdint.h>
#include "trashwin.h"
#include "ui.h"
#include "wm.h"
#include "console.h"
#include "fs.h"
#include "kstring.h"
#include "heap.h"
#include "keyboard.h"

#define TR_MAX 12
#define TR_ROW_H 36
static char tnames[TR_MAX][48];
static uint32_t tsize[TR_MAX];
static int tcnt, tsel, tscroll;
static int tr_id = -1;

static void scan_trash(void) {
    tcnt = 0;
    const char *n; uint32_t sz;
    for (int i = 0; fs_nth(i, &n, &sz) == 0 && tcnt < TR_MAX; i++) {
        if (n[0] != 't' || n[1] != 'r' || n[2] != 'a' || n[3] != 's' || n[4] != 'h' || n[5] != '/') continue;
        int q = 0; for (int j = 6; n[j] && q < 47; j++) tnames[tcnt][q++] = n[j];
        tnames[tcnt][q] = 0;
        tsize[tcnt] = sz;
        tcnt++;
    }
    if (tsel >= tcnt) tsel = tcnt - 1;
    if (tsel < 0 && tcnt > 0) tsel = 0;
}
static int tr_path(const char *name, char *out, int max) {
    int p = 0; const char *pfx = "trash/"; while (*pfx) out[p++] = *pfx++;
    while (*name && p < max - 1) out[p++] = *name++;
    out[p] = 0;
    return *name == 0;
}

struct tr_geom { int list_y, list_h, rows, btn_y, btn_w; };
static void tr_geom(int w, int h, struct tr_geom *g) {
    (void)w;
    g->list_y = 40;
    g->btn_y = h - 46;
    g->list_h = g->btn_y - g->list_y - 8;
    g->rows = g->list_h / TR_ROW_H;
    if (g->rows < 1) g->rows = 1;
    g->btn_w = (w - 32 - 10) / 2;
}

static void ensure_visible(int rows) {
    if (tsel < tscroll) tscroll = tsel;
    if (tsel >= tscroll + rows) tscroll = tsel - rows + 1;
    if (tscroll < 0) tscroll = 0;
    if (tscroll > tcnt - rows) tscroll = tcnt - rows;
    if (tscroll < 0) tscroll = 0;
}

static void tr_draw(int id, int x, int y, int w, int h) {
    (void)id;
    const ui_theme_t *t = ui_theme();
    struct tr_geom g; tr_geom(w, h, &g);
    ensure_visible(g.rows);

    /* header */
    char cnt[32]; int p = 0;
    const char *lbl = tcnt == 1 ? "ITEM" : "ITEMS";
    p = ui_itoa(tcnt, cnt);
    cnt[p++] = ' ';
    while (*lbl) cnt[p++] = *lbl++;
    cnt[p] = 0;
    ui_text(x + 18, y + 15, cnt, t->text_dim, 1);
    ui_text_r(x + w - 18, y + 15, "right-click a file to delete", t->text_mute, 1);

    if (tcnt == 0) {
        ui_icon_c(UI_ICON_TRASH, x + w / 2, y + 128, 48);
        ui_text_c(x + w / 2, y + 178, "Recycle Bin is empty", t->text, 2);
        ui_text_c(x + w / 2, y + 204, "Deleted files appear here until you empty.", t->text_dim, 1);
        ui_text_c(x + w / 2, y + 222, "Right-click a desktop file to move it here.", t->text_mute, 1);
    } else {
        /* list panel */
        ui_inset(x + 12, y + g.list_y - 2, w - 24, g.list_h + 4, 12, 0);
        for (int row = 0; row < g.rows; row++) {
            int i = tscroll + row;
            if (i >= tcnt) break;
            int tx = x + 18, ty = y + g.list_y + row * TR_ROW_H;
            int tw = w - 36, th = TR_ROW_H - 4;
            int hov = ui_hover(tx, ty, tw, th);
            int sel = (i == tsel);
            if (sel) {
                console_round(tx, ty, tw, th, 8, t->accent_soft);
                console_round_border(tx, ty, tw, th, 8, 1, t->accent, 130);
            } else if (hov) {
                console_round(tx, ty, tw, th, 8, t->surface2);
            }
            ui_icon(UI_ICON_DOC, tx + 8, ty + 6, 20);
            ui_text_fit(tx + 38, ty + 12, tw - 38 - 92, tnames[i], sel ? t->text : t->text_dim, 1);
            char sb[24]; ui_format_size(tsize[i], sb);
            ui_text_r(tx + tw - 12, ty + 12, sb, t->text_mute, 1);
        }
        /* scrollbar if needed */
        if (tcnt > g.rows) {
            int track_x = x + w - 13, track_y = y + g.list_y + 2, track_h = g.list_h - 8;
            console_round(track_x, track_y, 4, track_h, 2, t->surface2);
            int thumb_h = track_h * g.rows / tcnt; if (thumb_h < 14) thumb_h = 14;
            int maxs = tcnt - g.rows;
            int thumb_y = track_y + (maxs > 0 ? (track_h - thumb_h) * tscroll / maxs : 0);
            console_round(track_x, thumb_y, 4, thumb_h, 2, t->accent);
            int i = tscroll + g.rows;
            if (i < tcnt) {
                /* down arrow hint */
                console_line_alpha(x + w - 15, y + g.list_y + g.list_h - 8, x + w - 11, y + g.list_y + g.list_h - 4, 1, t->text_mute, 180);
                console_line_alpha(x + w - 11, y + g.list_y + g.list_h - 4, x + w - 7, y + g.list_y + g.list_h - 8, 1, t->text_mute, 180);
            }
        }
    }

    /* action bar */
    int by = y + g.btn_y, bw = g.btn_w, bh = 34;
    int can = (tcnt > 0 && tsel >= 0 && tsel < tcnt);
    ui_button(x + 16, by, bw, bh, "Restore", can ? UI_BTN_PRIMARY : UI_BTN_DISABLED, can && ui_hover(x + 16, by, bw, bh));
    ui_button(x + 16 + bw + 10, by, bw, bh, "Empty Bin", tcnt > 0 ? UI_BTN_DANGER : UI_BTN_DISABLED, tcnt > 0 && ui_hover(x + 16 + bw + 10, by, bw, bh));
}

static void tr_restore_selected(void) {
    if (tsel < 0 || tsel >= tcnt) return;
    char src[64], dst[64];
    if (!tr_path(tnames[tsel], src, sizeof(src))) return;
    int p = 0; const char *x = tnames[tsel]; while (*x) dst[p++] = *x++; dst[p] = 0;
    uint32_t sz = 0;
    if (fs_size(src, &sz) == 0) {
        uint8_t *data = kmalloc(sz ? sz : 1);
        if (data) {
            int ok = fs_read(src, data, sz, NULL) == FS_OK &&
                     fs_write(dst, data, sz) == FS_OK;
            kfree(data);
            if (ok) fs_delete(src);
        }
    }
    scan_trash();
}
static void tr_empty_all(void) {
    for (int i = 0; i < tcnt; i++) {
        char path[64];
        if (tr_path(tnames[i], path, sizeof(path))) fs_delete(path);
    }
    scan_trash(); tsel = 0; tscroll = 0;
}

static void tr_click(int id, int lx, int ly) {
    int wx, wy, ww, wh;
    if (!wm_rect(id, &wx, &wy, &ww, &wh)) return;
    (void)wx; (void)wy;
    int w = ww - 2, h = wh - WM_TITLE_H - 1;
    struct tr_geom g; tr_geom(w, h, &g);
    if (ly >= g.list_y && ly < g.list_y + g.list_h && lx >= 12 && lx < w - 12) {
        int row = (ly - g.list_y) / TR_ROW_H;
        int i = tscroll + row;
        if (row >= 0 && row < g.rows && i >= 0 && i < tcnt) { tsel = i; return; }
    }
    if (ly >= g.btn_y && ly < g.btn_y + 34) {
        if (lx >= 16 && lx < 16 + g.btn_w) { tr_restore_selected(); return; }
        if (lx >= 16 + g.btn_w + 10 && lx < 16 + 2 * g.btn_w + 10) { tr_empty_all(); return; }
    }
}
static void tr_key(int id, int k) {
    int wx, wy, ww, wh;
    if (!wm_rect(id, &wx, &wy, &ww, &wh)) return;
    (void)wx; (void)wy;
    int w = ww - 2, h = wh - WM_TITLE_H - 1;
    struct tr_geom g; tr_geom(w, h, &g);
    (void)g;
    if (k == KEY_DOWN) { if (tsel < tcnt - 1) tsel++; else if (tsel < 0 && tcnt > 0) tsel = 0; }
    else if (k == KEY_UP) { if (tsel > 0) tsel--; }
    else if (k == '\n') tr_restore_selected();
    else if (k == 'r' || k == 'R') { scan_trash(); }
}
int trashwin_open(void) {
    if (tr_id >= 0 && wm_is_open_as(tr_id, "Recycle Bin")) { wm_focus(tr_id); return tr_id; }
    tr_id = -1; scan_trash(); tsel = tcnt > 0 ? 0 : -1; tscroll = 0;
    tr_id = wm_open("Recycle Bin", 190, 84, 420, 440, tr_draw, tr_key, tr_click);
    wm_set_icon(tr_id, UI_ICON_TRASH);
    return tr_id;
}
void trash_move_file(const char *name) {
    if (!name || !name[0]) return;
    uint32_t sz = 0;
    if (fs_size(name, &sz) != 0) return;
    char dst[32];
    if (!tr_path(name, dst, sizeof(dst)) || strlen(dst) > 31) return;
    uint8_t *data = kmalloc(sz ? sz : 1);
    if (!data) return;
    int ok = fs_read(name, data, sz, NULL) == FS_OK &&
             fs_write(dst, data, sz) == FS_OK;
    kfree(data);
    if (ok) fs_delete(name);
}

int trashwin_id(void) { return tr_id; }

void trashwin_scroll(int d) {
    if (tr_id < 0 || !wm_is_open_as(tr_id, "Recycle Bin")) return;
    int wx, wy, ww, wh;
    if (!wm_rect(tr_id, &wx, &wy, &ww, &wh)) return;
    struct tr_geom g;
    tr_geom(ww - 2, wh - WM_TITLE_H - 1, &g);
    int maxs = tcnt - g.rows;
    if (maxs < 0) maxs = 0;
    tscroll -= d * 2;
    if (tscroll < 0) tscroll = 0;
    if (tscroll > maxs) tscroll = maxs;
}
