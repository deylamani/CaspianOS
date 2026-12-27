#include <stdint.h>
#include "taskman.h"
#include "ui.h"
#include "wm.h"
#include "console.h"
#include "kstring.h"
#include "pit.h"
#include "pmm.h"
#include "heap.h"
#include "fs.h"

#define TM_MAX_ROWS 9

static int tm_id = -1;

static void ts_cat(char *b, int *p, const char *s) { while (*s) b[(*p)++] = *s++; }
static void ts_num(char *b, int *p, uint64_t v) {
    char t[24]; int n = 0;
    if (!v) t[n++] = '0';
    while (v) { t[n++] = (char)('0' + v % 10); v /= 10; }
    while (n) b[(*p)++] = t[--n];
}
static void ts_2d(char *b, int *p, int v) {
    if (v < 10) b[(*p)++] = '0';
    ts_num(b, p, (uint64_t)v);
}
static void ts_mb10(char *b, int *p, uint64_t tenths) {
    ts_num(b, p, tenths / 10);
    b[(*p)++] = '.';
    b[(*p)++] = (char)('0' + (int)(tenths % 10));
}

static void stat_bar(int x, int y, int w, int h, int pct, uint32_t col) {
    const ui_theme_t *t = ui_theme();
    console_round(x, y, w, h, h / 2, t->well);
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    int fw = (w - 2) * pct / 100;
    if (fw > 0) console_round(x + 1, y + 1, fw, h - 2, (h - 2) / 2, col);
}

static void tm_row(int id, int x, int y, int w, int *shown) {
    const ui_theme_t *t = ui_theme();
    int bx = x + w - 16 - 56;
    int ry = y;
    int focused = (id == wm_focused());
    int min = wm_is_minimized(id);
    int hov = ui_hover(x + 22, ry, w - 44, 20);
    if (hov) console_round(x + 22, ry, w - 44, 20, 6, t->surface2);
    int ic = wm_icon(id);
    if (ic >= 0) ui_icon(ic, x + 28, ry + 3, 14);
    else console_circle(x + 35, ry + 10, 4, t->accent);
    int icon_adv = (ic >= 0) ? 20 : 14;
    ui_text_fit(x + 28 + icon_adv, ry + 6, bx - icon_adv - 76, wm_title(id),
                focused ? t->text : t->text_dim, 1);
    const char *st = min ? "MIN" : (focused ? "ACTIVE" : "OPEN");
    ui_text_r(bx - 10, ry + 6, st, focused ? t->accent_hi : t->text_mute, 1);
    ui_button(bx, ry + 1, 56, 18, "Close", UI_BTN_NORMAL, ui_hover(bx, ry + 1, 56, 18));
    (*shown)++;
}

static void tm_draw(int id, int x, int y, int w, int h) {
    (void)id; (void)h;
    const ui_theme_t *t = ui_theme();

    /* system stats card */
    ui_card(x + 14, y + 12, w - 28, 196, 14);
    ui_text(x + 28, y + 24, "SYSTEM", t->accent_hi, 1);

    uint64_t usable = pmm_usable_count(), fpages = pmm_free_count();
    uint64_t used_pages = usable > fpages ? usable - fpages : 0;
    int mem_pct = usable ? (int)(used_pages * 100 / usable) : 0;
    uint64_t used10 = used_pages * 10 / 256, tot10 = usable * 10 / 256;

    uint64_t heap_free = heap_free_bytes();
    uint64_t heap_total = 4ull * 1024 * 1024;
    uint64_t heap_used = heap_total > heap_free ? heap_total - heap_free : 0;
    int heap_pct = (int)(heap_used * 100 / heap_total);
    uint64_t hu10 = heap_used * 10 / (1024 * 1024);
    uint64_t ht10 = heap_total * 10 / (1024 * 1024);

    uint32_t files = 0, dsec = 0, fsec = 0;
    fs_stats(&files, &dsec, &fsec);
    uint64_t sec_tot = (uint64_t)dsec + fsec;
    int disk_pct = sec_tot ? (int)((uint64_t)dsec * 100 / sec_tot) : 0;
    uint64_t free10 = (uint64_t)fsec * 10 / 2048;   /* 512-byte sectors -> 0.1 MiB */

    uint64_t ticks = pit_ticks();
    uint64_t secs = ticks / 100;
    int hh = (int)((secs / 3600) % 100);
    int mm = (int)((secs / 60) % 60);
    int ss = (int)(secs % 60);

    const char *labels[4] = { "Memory", "Kernel Heap", "CaspianFS", "Uptime" };
    int pcts[4] = { mem_pct, heap_pct, disk_pct, 0 };
    uint32_t bars[4] = { t->accent, t->success, t->warn, t->text_mute };

    for (int i = 0; i < 4; i++) {
        int ry = y + 44 + i * 38;
        ui_text(x + 28, ry, labels[i], t->text, 2);
        char val[80]; int p = 0;
        if (i == 0) {
            ts_mb10(val, &p, used10); ts_cat(val, &p, " / "); ts_mb10(val, &p, tot10); ts_cat(val, &p, " MB");
        } else if (i == 1) {
            ts_mb10(val, &p, hu10); ts_cat(val, &p, " / "); ts_mb10(val, &p, ht10); ts_cat(val, &p, " MB");
        } else if (i == 2) {
            ts_num(val, &p, files); ts_cat(val, &p, " files  |  ");
            ts_num(val, &p, free10 / 10); ts_cat(val, &p, "."); ts_num(val, &p, free10 % 10);
            ts_cat(val, &p, " MB free");
        } else {
            ts_2d(val, &p, hh); ts_cat(val, &p, ":"); ts_2d(val, &p, mm); ts_cat(val, &p, ":");
            ts_2d(val, &p, ss); ts_cat(val, &p, "  (PIT 100 Hz)");
        }
        val[p] = 0;
        if (i < 3) ui_text_fit_r(x + w - 74, ry + 2, w - 190, val, t->text_dim, 1);
        else ui_text_fit_r(x + w - 28, ry + 2, w - 180, val, t->text_dim, 1);
        if (i < 3) {
            char pb[16]; int q = 0;
            ts_num(pb, &q, (uint64_t)pcts[i]); ts_cat(pb, &q, "%"); pb[q] = 0;
            stat_bar(x + 28, ry + 22, w - 28 - 28 - 52, 7, pcts[i], bars[i]);
            ui_text_r(x + w - 28, ry + 20, pb, t->text_mute, 1);
        }
    }

    /* open windows card */
    int cy = y + 218;
    int ch = y + h - 12 - cy;
    if (ch < 100) ch = 100;
    ui_card(x + 14, cy, w - 28, ch, 14);
    int nwin = wm_count();
    char hb[48]; int p = 0;
    ts_cat(hb, &p, "OPEN WINDOWS ("); ts_num(hb, &p, (uint64_t)nwin);
    ts_cat(hb, &p, "/"); ts_num(hb, &p, WM_MAX); ts_cat(hb, &p, ")"); hb[p] = 0;
    ui_text(x + 28, cy + 14, hb, t->text_mute, 1);

    int shown = 0;
    int ry = cy + 36;
    for (int i = 0; i < WM_MAX && shown < TM_MAX_ROWS; i++) {
        if (!wm_is_open(i)) continue;
        tm_row(i, x + 0, ry, w, &shown);
        ry += 22;
    }
    if (shown == 0) {
        ui_text(x + 28, ry + 8, "No open windows - launch an app from Start", t->text_mute, 1);
    }
}

static void tm_click(int id, int lx, int ly) {
    (void)id;
    int wx, wy, ww, wh;
    if (!wm_rect(id, &wx, &wy, &ww, &wh)) return;
    int w = ww - 2;
    int cy = 218;
    int ry = cy + 36;
    int shown = 0;
    for (int i = 0; i < WM_MAX && shown < TM_MAX_ROWS; i++) {
        if (!wm_is_open(i)) continue;
        int bx = w - 16 - 56;
        if (lx >= bx && lx < bx + 56 && ly >= ry + 1 && ly < ry + 19) {
            wm_close(i);
            return;
        }
        shown++;
        ry += 22;
    }
}

static void tm_key(int id, int k) {
    (void)id;
    if (k == 27) return;
}

int taskman_open(void) {
    if (tm_id >= 0 && wm_is_open_as(tm_id, "System Monitor")) { wm_focus(tm_id); return tm_id; }
    tm_id = -1;
    tm_id = wm_open("System Monitor", 300, 120, 660, 500, tm_draw, tm_key, tm_click);
    wm_set_icon(tm_id, UI_ICON_TASKS);
    return tm_id;
}
