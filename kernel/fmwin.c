#include <stdint.h>
#include "fmwin.h"
#include "ui.h"
#include "wm.h"
#include "console.h"
#include "fs.h"
#include "kstring.h"
#include "keyboard.h"
#include "trashwin.h"
#include "users.h"
#include "pit.h"

#define FMAX 48
#define FM_ROW_H 32
#define FM_TOOL_H 46
#define FM_STATUS_H 24
#define FM_SIDE_W 158
#define FM_DETAIL_W 226
#define PLACE_ROW_H 25
#define PLACE_COUNT 9
#define PLACE_FIRST_Y (FM_TOOL_H + 24)

struct fm_entry {
    char name[48];      /* display name; folders end with '/' */
    char path[40];      /* full CaspianFS path (folder: prefix without trailing '/') */
    uint32_t size;
    uint8_t isdir;
};

static struct fm_entry ents[FMAX];
static int fcnt, fsel = -1, fscroll;
static int view_root;           /* 1 = flat view of the whole CaspianFS volume */
static char cur_prefix[24];     /* folder path relative to the user's home */
static char path_label[72];
static char detail[512];
static int detail_n, detail_isdir;
static int fm_id = -1;
static int new_open;
static char new_name[32];
static int new_len;
static char new_error[64];

static void copy_str(char *dst, int max, const char *src) {
    int i = 0;
    while (src && src[i] && i < max - 1) { dst[i] = src[i]; i++; }
    dst[i] = 0;
}

static void home_base(char *out, int max) {
    const char *h = user_home();
    if (h[0] == '/') h++;
    copy_str(out, max, h);
}

static void build_path_label(void) {
    if (view_root) { copy_str(path_label, sizeof(path_label), "CaspianFS"); return; }
    int p = 0;
    const char *home = "Home";
    while (*home && p < 70) path_label[p++] = *home++;
    const char *s = cur_prefix;
    while (*s && p < 66) {
        /* " / component" */
        path_label[p++] = ' ';
        path_label[p++] = '/';
        path_label[p++] = ' ';
        while (*s && *s != '/' && p < 70) path_label[p++] = *s++;
        if (*s == '/') s++;
    }
    path_label[p] = 0;
}

static int entry_before(const struct fm_entry *a, const struct fm_entry *b) {
    if (a->isdir != b->isdir) return a->isdir > b->isdir;
    return strcmp(a->name, b->name) < 0;
}

static void add_entry(const char *name, const char *path, uint32_t size, int isdir) {
    if (fcnt >= FMAX) return;
    struct fm_entry *e = &ents[fcnt];
    copy_str(e->name, sizeof(e->name), name);
    copy_str(e->path, sizeof(e->path), path);
    e->size = size;
    e->isdir = (uint8_t)(isdir ? 1 : 0);
    fcnt++;
}

static void refresh(void) {
    fcnt = 0;
    if (view_root) {
        const char *n; uint32_t sz;
        for (int i = 0; fs_nth(i, &n, &sz) == 0 && fcnt < FMAX; i++) {
            if (!n || n[0] == '.') continue;
            int len = 0; while (n[len]) len++;
            if (len >= 5 && !strcmp(n + len - 5, ".keep")) continue;
            add_entry(n, n, sz, 0);
        }
    } else {
        char base[24];
        home_base(base, sizeof(base));
        char pfx[40]; int plen = 0;
        for (int i = 0; base[i] && plen < 38; i++) pfx[plen++] = base[i];
        if (cur_prefix[0]) {
            pfx[plen++] = '/';
            for (int i = 0; cur_prefix[i] && plen < 39; i++) pfx[plen++] = cur_prefix[i];
        }
        pfx[plen] = 0;
        const char *n; uint32_t sz;
        for (int i = 0; fs_nth(i, &n, &sz) == 0; i++) {
            if (!n || strncmp(n, pfx, (size_t)plen) != 0) continue;
            if (n[plen] != '/') continue;
            const char *rest = n + plen + 1;
            if (!rest[0] || rest[0] == '.') continue;
            const char *slash = rest;
            while (*slash && *slash != '/') slash++;
            if (*slash == '/') {
                char disp[48], fpath[40];
                int clen = (int)(slash - rest);
                if (clen <= 0 || clen > 44) continue;
                for (int k = 0; k < clen; k++) disp[k] = rest[k];
                disp[clen] = '/'; disp[clen + 1] = 0;
                int dup = 0;
                for (int k = 0; k < fcnt; k++)
                    if (ents[k].isdir && !strcmp(ents[k].name, disp)) { dup = 1; break; }
                if (dup) continue;
                int fp = 0;
                for (int k = 0; k < plen && fp < 38; k++) fpath[fp++] = pfx[k];
                fpath[fp++] = '/';
                for (int k = 0; k < clen && fp < 39; k++) fpath[fp++] = rest[k];
                fpath[fp] = 0;
                add_entry(disp, fpath, 0, 1);
            } else {
                if (fcnt >= FMAX) break;
                add_entry(rest, n, sz, 0);
            }
        }
    }
    for (int i = 0; i < fcnt; i++) {
        for (int j = i + 1; j < fcnt; j++) {
            if (entry_before(&ents[j], &ents[i])) {
                struct fm_entry tmp = ents[i];
                ents[i] = ents[j];
                ents[j] = tmp;
            }
        }
    }
    if (fsel >= fcnt) fsel = fcnt - 1;
    build_path_label();
}

static void load_detail(void) {
    detail[0] = 0; detail_n = 0; detail_isdir = 0;
    if (fsel < 0 || fsel >= fcnt) return;
    detail_isdir = ents[fsel].isdir;
    if (detail_isdir) return;
    uint32_t sz = 0;
    if (fs_size(ents[fsel].path, &sz) == 0 && sz > 0) {
        if (sz > 500) sz = 500;
        fs_read(ents[fsel].path, (uint8_t *)detail, sz, NULL);
        detail[sz] = 0; detail_n = (int)sz;
    }
}

static int rows_visible(int h) {
    int body = h - FM_TOOL_H - FM_STATUS_H - 26;
    int rows = body / FM_ROW_H;
    if (rows < 1) rows = 1;
    return rows;
}

static void ensure_visible(int rows) {
    if (fsel < 0) { fscroll = 0; return; }
    if (fsel < fscroll) fscroll = fsel;
    if (fsel >= fscroll + rows) fscroll = fsel - rows + 1;
    if (fscroll > fcnt - rows) fscroll = fcnt - rows;
    if (fscroll < 0) fscroll = 0;
}

static void reset_view(void) {
    refresh();
    fsel = fcnt > 0 ? 0 : -1;
    fscroll = 0;
    load_detail();
}

static void toolbar_geom(int w, int *new_x, int *open_x, int *up_x, int *trash_x, int *ref_x) {
    *ref_x = w - 10 - 92;
    *trash_x = *ref_x - 6 - 76;
    *up_x = *trash_x - 6 - 56;
    *open_x = *up_x - 6 - 68;
    *new_x = *open_x - 6 - 76;
}

struct place_def {
    const char *label;
    int icon;
    int kind;           /* 0 = home folder, 1 = whole volume, 2 = recycle bin */
    const char *dir;
};

static const struct place_def places[PLACE_COUNT] = {
    { "Home",        UI_ICON_FILES,  0, "" },
    { "Desktop",     UI_ICON_FOLDER, 0, "Desktop" },
    { "Documents",   UI_ICON_FOLDER, 0, "Documents" },
    { "Downloads",   UI_ICON_FOLDER, 0, "Downloads" },
    { "Music",       UI_ICON_FOLDER, 0, "Music" },
    { "Pictures",    UI_ICON_PHOTOS, 0, "Pictures" },
    { "Videos",      UI_ICON_FOLDER, 0, "Videos" },
    { "CaspianFS",   UI_ICON_FOLDER, 1, "" },
    { "Recycle Bin", UI_ICON_TRASH,  2, "" },
};

static int selected_place(void) {
    if (view_root) return 7;
    if (!cur_prefix[0]) return 0;
    for (int i = 1; i <= 6; i++) {
        const char *d = places[i].dir;
        int n = 0; while (d[n]) n++;
        if (!strncmp(cur_prefix, d, (size_t)n) &&
            (cur_prefix[n] == 0 || cur_prefix[n] == '/'))
            return i;
    }
    return 0;
}

static void goto_place(int idx) {
    if (idx < 0 || idx >= PLACE_COUNT) return;
    if (places[idx].kind == 2) { trashwin_open(); return; }
    view_root = places[idx].kind == 1;
    copy_str(cur_prefix, sizeof(cur_prefix), places[idx].kind == 0 ? places[idx].dir : "");
    reset_view();
}

static void fm_draw(int id, int x, int y, int w, int h) {
    (void)id;
    const ui_theme_t *t = ui_theme();
    int rows = rows_visible(h);
    ensure_visible(rows);

    /* toolbar */
    console_rect(x, y, w, FM_TOOL_H, t->content2);
    console_rect(x, y + FM_TOOL_H - 1, w, 1, t->border);
    ui_icon(UI_ICON_FILES, x + 12, y + 11, 24);
    ui_text(x + 44, y + 15, "Files", t->text, 2);
    int nx, ox, ux, tx, rx;
    toolbar_geom(w, &nx, &ox, &ux, &tx, &rx);
    int crumb_x = x + 44 + ui_text_w("Files", 2) + 10;
    int crumb_w = (x + nx) - crumb_x - 8;
    if (crumb_w > 16) ui_text_fit(crumb_x, y + 21, crumb_w, path_label, t->text_dim, 1);

    int can = (fsel >= 0 && fsel < fcnt);
    int can_trash = can && !ents[fsel].isdir;
    ui_button(x + nx, y + 8, 76, 30, "New File", UI_BTN_SOFT,
              ui_hover(x + nx, y + 8, 76, 30));
    ui_button(x + ox, y + 8, 68, 30, "Open", can ? UI_BTN_PRIMARY : UI_BTN_DISABLED, can && ui_hover(x + ox, y + 8, 68, 30));
    ui_button(x + ux, y + 8, 56, 30, "Up", UI_BTN_NORMAL, ui_hover(x + ux, y + 8, 56, 30));
    ui_button(x + tx, y + 8, 76, 30, "Trash", can_trash ? UI_BTN_NORMAL : UI_BTN_DISABLED, can_trash && ui_hover(x + tx, y + 8, 76, 30));
    ui_button(x + rx, y + 8, 92, 30, "Refresh", UI_BTN_NORMAL, ui_hover(x + rx, y + 8, 92, 30));

    /* sidebar */
    int side_bottom = y + h - FM_STATUS_H;
    console_rect(x, y + FM_TOOL_H, FM_SIDE_W, side_bottom - (y + FM_TOOL_H), t->content2);
    console_rect(x + FM_SIDE_W - 1, y + FM_TOOL_H, 1, side_bottom - (y + FM_TOOL_H), t->border);
    int sx = x + 10, sy = y + FM_TOOL_H + 11;
    ui_text(sx + 4, sy, "PLACES", t->text_mute, 1);
    int sel_place = selected_place();
    for (int i = 0; i < PLACE_COUNT; i++) {
        int iy = y + PLACE_FIRST_Y + i * PLACE_ROW_H;
        int ih = PLACE_ROW_H - 1;
        int hov = ui_hover(sx, iy, FM_SIDE_W - 20, ih);
        int sel = (i == sel_place);
        if (sel) {
            console_round(sx, iy, FM_SIDE_W - 20, ih, 7, t->accent_soft);
            console_round_border(sx, iy, FM_SIDE_W - 20, ih, 7, 1, t->accent, 110);
        } else if (hov) {
            console_round(sx, iy, FM_SIDE_W - 20, ih, 7, t->surface2);
        }
        ui_icon(places[i].icon, sx + 8, iy + (ih - 16) / 2, 16);
        uint32_t fg = sel ? t->text : (places[i].kind == 2 ? (hov ? t->danger_text : t->text_dim) : (hov ? t->text : t->text_dim));
        ui_text_fit(sx + 30, iy + (ih - 8) / 2, FM_SIDE_W - 20 - 34, places[i].label, fg, 1);
    }

    /* storage card */
    int card_h = 70, card_y = side_bottom - card_h - 8;
    int items_end = y + PLACE_FIRST_Y + PLACE_COUNT * PLACE_ROW_H;
    if (card_y > items_end + 2) {
        ui_card(sx, card_y, FM_SIDE_W - 20, card_h, 10);
        ui_text(sx + 10, card_y + 8, "STORAGE", t->text_mute, 1);
        uint32_t files = 0, ds = 0, fr = 0;
        fs_stats(&files, &ds, &fr);
        int pct = ds ? (int)(((uint64_t)(ds - fr) * 100u) / ds) : 0;
        if (pct < 0) pct = 0;
        if (pct > 100) pct = 100;
        int bx = sx + 10, bw = FM_SIDE_W - 20 - 20, bby = card_y + 21;
        console_round(bx, bby, bw, 5, 2, t->surface3);
        int fillw = (bw * pct) / 100;
        if (fillw > 0) console_round(bx, bby, fillw, 5, 2, t->accent);
        char pb[24]; int p = ui_itoa(pct, pb);
        pb[p++] = '%'; pb[p++] = ' '; const char *u = "used"; while (*u) pb[p++] = *u++;
        pb[p] = 0;
        ui_text(sx + 10, card_y + 31, pb, t->text_dim, 1);
        char tb[32]; ui_format_size(ds * 512u, tb);
        ui_text_fit(sx + 10, card_y + 44, FM_SIDE_W - 40, tb, t->text_mute, 1);
        char fb[24]; int q = ui_itoa((long long)files, fb);
        fb[q++] = ' '; const char *fs2 = files == 1 ? "file" : "files"; while (*fs2) fb[q++] = *fs2++;
        fb[q] = 0;
        ui_text_fit(sx + 10, card_y + 57, FM_SIDE_W - 40, fb, t->text_mute, 1);
    }

    /* file list header */
    int list_x = x + FM_SIDE_W;
    int list_w = w - FM_SIDE_W - FM_DETAIL_W;
    int list_y = y + FM_TOOL_H + 26;
    console_rect(list_x, y + FM_TOOL_H, list_w, 26, t->content);
    ui_text(list_x + 14, y + FM_TOOL_H + 9, "NAME", t->text_mute, 1);
    ui_text_r(list_x + list_w - 12, y + FM_TOOL_H + 9, "SIZE", t->text_mute, 1);
    console_rect(list_x, y + FM_TOOL_H + 25, list_w, 1, t->border);

    if (fcnt == 0) {
        ui_icon_c(view_root ? UI_ICON_FOLDER : UI_ICON_FILES, list_x + list_w / 2, y + FM_TOOL_H + 104, 48);
        ui_text_fit_c(list_x + list_w / 2, y + FM_TOOL_H + 150, list_w - 20,
                      view_root ? "No files on this volume" : "This folder is empty", t->text, 2);
        ui_text_fit_c(list_x + list_w / 2, y + FM_TOOL_H + 178, list_w - 20,
                      "Use the sidebar to browse your folders.", t->text_mute, 1);
    } else {
        for (int row = 0; row < rows; row++) {
            int i = fscroll + row;
            if (i >= fcnt) break;
            int tx = list_x + 4, ty = list_y + row * FM_ROW_H, tw = list_w - 8, th = FM_ROW_H - 4;
            int hov = ui_hover(tx, ty, tw, th);
            int sel = (i == fsel);
            if (sel) {
                console_round(tx, ty, tw, th, 8, t->accent_soft);
                console_round_border(tx, ty, tw, th, 8, 1, t->accent, 130);
            } else if (hov) {
                console_round(tx, ty, tw, th, 8, t->surface2);
            }
            ui_icon(ents[i].isdir ? UI_ICON_FOLDER : UI_ICON_DOC, tx + 6, ty + 6, 18);
            ui_text_fit(tx + 30, ty + 8, tw - 30 - (ents[i].isdir ? 66 : 78),
                        ents[i].name, sel ? t->text : t->text_dim, 2);
            if (ents[i].isdir) {
                ui_text_r(tx + tw - 10, ty + 10, "Folder", t->text_mute, 1);
            } else {
                char sb[24]; ui_format_size(ents[i].size, sb);
                ui_text_r(tx + tw - 10, ty + 10, sb, t->text_mute, 1);
            }
        }
        if (fcnt > rows) {
            int track_x = list_x + list_w - 7, track_y = list_y + 2, track_h = rows * FM_ROW_H - 6;
            console_round(track_x, track_y, 4, track_h, 2, t->surface2);
            int thumb_h = track_h * rows / fcnt; if (thumb_h < 18) thumb_h = 18;
            int maxs = fcnt - rows;
            int thumb_y = track_y + (maxs > 0 ? (track_h - thumb_h) * fscroll / maxs : 0);
            console_round(track_x, thumb_y, 4, thumb_h, 2, t->accent);
        }
    }

    /* details pane */
    int dx = x + w - FM_DETAIL_W;
    int dy = y + FM_TOOL_H;
    int dh = side_bottom - dy;
    console_rect(dx, dy, FM_DETAIL_W, dh, t->content2);
    console_rect(dx, dy, 1, dh, t->border);
    ui_text(dx + 16, dy + 12, "DETAILS", t->text_mute, 1);
    int px = dx + 14, pw = FM_DETAIL_W - 28;
    int has_sel = (fsel >= 0 && fsel < fcnt);
    if (has_sel) {
        ui_text_fit(px, dy + 32, pw, ents[fsel].name, t->text, 2);
        if (detail_isdir) {
            ui_text(px, dy + 54, "Folder", t->accent_hi, 1);
            ui_text_r(dx + FM_DETAIL_W - 14, dy + 54, "home", t->text_mute, 1);
        } else {
            char sb[32]; ui_format_size(ents[fsel].size, sb);
            ui_text(px, dy + 54, sb, t->accent_hi, 1);
            ui_text_r(dx + FM_DETAIL_W - 14, dy + 54, detail_n ? "text file" : "empty", t->text_mute, 1);
        }
        ui_separator(px, dy + 70, pw);
        ui_text(px, dy + 82, "PREVIEW", t->text_mute, 1);
        int vy = dy + 98;
        int vh = dh - 98 - 12;
        ui_inset(px, vy, pw, vh, 10, 0);
        if (detail_isdir) {
            ui_icon_c(UI_ICON_FOLDER, px + pw / 2, vy + vh / 2 - 16, 40);
            ui_text_c(px + pw / 2, vy + vh / 2 + 16, "(folder)", t->text_mute, 1);
        } else if (detail_n <= 0) {
            ui_text_c(px + pw / 2, vy + vh / 2 - 4, "(empty file)", t->text_mute, 1);
        } else {
            int cols = (pw - 16) / 8;
            if (cols < 4) cols = 4;
            int lines = (vh - 12) / 14;
            int line = 0, col = 0;
            for (int i = 0; i < detail_n && line < lines; i++) {
                char ch = detail[i];
                if (ch == '\r') continue;
                if (ch == '\n') { line++; col = 0; continue; }
                if (ch == '\t') ch = ' ';
                if (col >= cols) { line++; col = 0; }
                if (line >= lines) break;
                char g[2] = { ch, 0 };
                ui_text(px + 8 + col * 8, vy + 8 + line * 14, g, t->text_dim, 1);
                col++;
            }
        }
    } else {
        ui_icon_c(UI_ICON_DOC, dx + FM_DETAIL_W / 2, dy + 78, 36);
        ui_text_c(dx + FM_DETAIL_W / 2, dy + 112, "No file selected", t->text_dim, 1);
        ui_text_c(dx + FM_DETAIL_W / 2, dy + 130, "Select a file to preview it.", t->text_mute, 1);
    }

    /* status bar */
    int status_y = y + h - FM_STATUS_H;
    console_rect(x, status_y, w, FM_STATUS_H, t->content2);
    console_rect(x, status_y, w, 1, t->border);
    char st[80]; int p = ui_itoa(fcnt, st);
    st[p++] = ' '; const char *w1 = fcnt == 1 ? "item" : "items"; while (*w1) st[p++] = *w1++;
    st[p++] = ' '; st[p++] = '|'; st[p++] = ' '; st[p++] = ' '; 
    const char *pl = path_label; while (*pl && p < 78) st[p++] = *pl++;
    st[p] = 0;
    ui_text_fit(x + 14, status_y + 8, w - 260, st, t->text_mute, 1);
    if (has_sel) ui_text_fit_r(x + w - 14, status_y + 8, 240, ents[fsel].path, t->text_dim, 1);

    if (new_open) {
        int mw = 430, mh = 190;
        int mx0 = x + (w - mw) / 2, my0 = y + (h - mh) / 2;
        console_rect_alpha(x, y, w, h, 0x050A12, 145);
        console_shadow(mx0, my0, mw, mh, 14, 8, 18, t->dark ? 150 : 75);
        console_round(mx0, my0, mw, mh, 14, t->surface);
        console_round_border(mx0, my0, mw, mh, 14, 1, t->border2, 255);
        ui_icon(UI_ICON_DOC, mx0 + 18, my0 + 16, 22);
        ui_text(mx0 + 48, my0 + 22, "New File", t->text, 2);
        ui_text(mx0 + 20, my0 + 54, "Create an empty file in the current folder.", t->text_dim, 1);
        int ix = mx0 + 18, iy = my0 + 76, iw = mw - 36, ih = 36;
        ui_inset(ix, iy, iw, ih, 9, 1);
        if (new_len == 0) {
            ui_text(ix + 12, iy + 16, "e.g. notes.txt", t->text_mute, 1);
        } else {
            ui_text_fit(ix + 12, iy + 10, iw - 32, new_name, t->text, 2);
        }
        if ((int)((pit_ticks() / 50) & 1)) {
            int tw = new_len ? ui_text_w(new_name, 2) : 0;
            if (tw > iw - 32) tw = iw - 32;
            console_round(ix + 12 + tw + 1, iy + 10, 2, 16, 1, t->accent);
        }
        if (new_error[0])
            ui_text_fit(mx0 + 20, my0 + 122, mw - 40, new_error, t->danger_text, 1);
        int by = my0 + mh - 42;
        ui_button(mx0 + mw - 20 - 90, by, 90, 32, "Cancel", UI_BTN_NORMAL,
                  ui_hover(mx0 + mw - 20 - 90, by, 90, 32));
        ui_button(mx0 + mw - 20 - 90 - 8 - 90, by, 90, 32, "Create", UI_BTN_PRIMARY,
                  ui_hover(mx0 + mw - 20 - 90 - 8 - 90, by, 90, 32));
    }
}

static void new_begin(void) {
    new_open = 1;
    new_len = 0;
    new_name[0] = 0;
    new_error[0] = 0;
}

static int new_path(char *out, int max) {
    int p = 0;
    if (view_root) {
        /* The volume root has no prefix. */
    } else {
        char base[24];
        home_base(base, sizeof(base));
        for (int i = 0; base[i]; i++) {
            if (p >= max - 1) return 0;
            out[p++] = base[i];
        }
        if (cur_prefix[0]) {
            if (p >= max - 1) return 0;
            out[p++] = '/';
            for (int i = 0; cur_prefix[i]; i++) {
                if (p >= max - 1) return 0;
                out[p++] = cur_prefix[i];
            }
        }
        if (p >= max - 1) return 0;
        out[p++] = '/';
    }
    for (int i = 0; i < new_len; i++) {
        if (p >= max - 1) return 0;
        out[p++] = new_name[i];
    }
    if (new_name[new_len] || p <= 0 || p > 31) return 0;
    out[p] = 0;
    return 1;
}

static void new_create(void) {
    if (new_len <= 0) {
        copy_str(new_error, sizeof(new_error), "Enter a file name.");
        return;
    }
    char path[40];
    if (!new_path(path, sizeof(path))) {
        copy_str(new_error, sizeof(new_error), "Name is too long for this folder.");
        return;
    }
    uint32_t old_size = 0;
    if (fs_size(path, &old_size) == FS_OK) {
        copy_str(new_error, sizeof(new_error), "A file with that name already exists.");
        return;
    }
    int rc = fs_write(path, "", 0);
    if (rc != FS_OK) {
        copy_str(new_error, sizeof(new_error), fs_strerror(rc));
        return;
    }
    new_open = 0;
    refresh();
    fsel = -1;
    for (int i = 0; i < fcnt; i++) {
        if (!strcmp(ents[i].path, path)) { fsel = i; break; }
    }
    load_detail();
}

static int new_dialog_hit(int lx, int ly, int w, int h, int *create) {
    int mw = 430, mh = 190;
    int mx0 = (w - mw) / 2, my0 = (h - mh) / 2;
    int by = my0 + mh - 42;
    if (ly < by || ly >= by + 32) return 0;
    int cancel_x = mx0 + mw - 20 - 90;
    int create_x = cancel_x - 8 - 90;
    if (lx >= cancel_x && lx < cancel_x + 90) { *create = 0; return 1; }
    if (lx >= create_x && lx < create_x + 90) { *create = 1; return 1; }
    return 0;
}

static void do_open(void) {
    if (fsel < 0 || fsel >= fcnt) return;
    if (ents[fsel].isdir) {
        /* Enter the folder: convert its absolute prefix to a home-relative path. */
        char base[24];
        home_base(base, sizeof(base));
        int blen = 0; while (base[blen]) blen++;
        const char *fp = ents[fsel].path;
        if (!strncmp(fp, base, (size_t)blen) && fp[blen] == '/') {
            copy_str(cur_prefix, sizeof(cur_prefix), fp + blen + 1);
            reset_view();
        }
        return;
    }
    extern int notepad_open_file(const char *);
    notepad_open_file(ents[fsel].path);
}

static void do_up(void) {
    if (view_root) {
        view_root = 0;
        cur_prefix[0] = 0;
        reset_view();
        return;
    }
    if (!cur_prefix[0]) {
        view_root = 1;
        reset_view();
        return;
    }
    int len = 0; while (cur_prefix[len]) len++;
    int cut = len;
    while (cut > 0 && cur_prefix[cut - 1] != '/') cut--;
    if (cut > 0) cut--;             /* drop the slash too */
    cur_prefix[cut] = 0;
    reset_view();
}

static void do_trash(void) {
    if (fsel < 0 || fsel >= fcnt || ents[fsel].isdir) return;
    char p[40]; copy_str(p, sizeof(p), ents[fsel].path);
    trash_move_file(p);
    refresh();
    if (fsel >= fcnt) fsel = fcnt - 1;
    if (fsel < 0 && fcnt > 0) fsel = 0;
    load_detail();
}

static void fm_click(int id, int lx, int ly) {
    int wx, wy, ww, wh;
    if (!wm_rect(id, &wx, &wy, &ww, &wh)) return;
    (void)wx; (void)wy;
    int w = ww - 2, h = wh - WM_TITLE_H - 1;
    int rows = rows_visible(h);

    /* toolbar buttons */
    int nx, ox, ux, tx, rx;
    toolbar_geom(w, &nx, &ox, &ux, &tx, &rx);
    if (new_open) {
        int create = 0;
        if (new_dialog_hit(lx, ly, w, h, &create)) {
            if (create) new_create();
            else new_open = 0;
        }
        return;
    }
    if (ly >= 8 && ly < 38) {
        if (lx >= nx && lx < nx + 76) { new_begin(); return; }
        if (lx >= ox && lx < ox + 68) { do_open(); return; }
        if (lx >= ux && lx < ux + 56) { do_up(); return; }
        if (lx >= tx && lx < tx + 76) { do_trash(); return; }
        if (lx >= rx && lx < rx + 92) { refresh(); load_detail(); return; }
    }
    /* sidebar places */
    if (lx >= 0 && lx < FM_SIDE_W) {
        if (ly >= PLACE_FIRST_Y) {
            int rel = ly - PLACE_FIRST_Y;
            int idx = rel / PLACE_ROW_H;
            if (idx >= 0 && idx < PLACE_COUNT && rel % PLACE_ROW_H < PLACE_ROW_H - 1)
                goto_place(idx);
        }
        return;
    }
    /* list */
    int list_x = FM_SIDE_W;
    int list_w = w - FM_SIDE_W - FM_DETAIL_W;
    int list_y = FM_TOOL_H + 26;
    if (lx >= list_x + 4 && lx < list_x + list_w - 4 && ly >= list_y && ly < list_y + rows * FM_ROW_H) {
        int rel = ly - list_y;
        int row = rel / FM_ROW_H;
        if (rel % FM_ROW_H >= FM_ROW_H - 4) return;
        int i = fscroll + row;
        if (i >= 0 && i < fcnt) { fsel = i; load_detail(); }
    }
}

static void fm_key(int id, int k) {
    int wx, wy, ww, wh;
    if (!wm_rect(id, &wx, &wy, &ww, &wh)) return;
    (void)wx; (void)wy;
    int rows = rows_visible(wh - WM_TITLE_H - 1);
    if (new_open) {
        if (k == 27) { new_open = 0; return; }
        if (k == '\b') {
            if (new_len > 0) new_name[--new_len] = 0;
            new_error[0] = 0;
            return;
        }
        if (k == '\n') { new_create(); return; }
        if (k >= 32 && k < 127 && new_len < 31) {
            if (k == '/' || k == ':' || k == '\\') {
                copy_str(new_error, sizeof(new_error), "That character is not allowed.");
                return;
            }
            new_name[new_len++] = (char)k;
            new_name[new_len] = 0;
            new_error[0] = 0;
        }
        return;
    }
    if (k == KEY_DOWN) { if (fsel < fcnt - 1) fsel++; else if (fsel < 0 && fcnt > 0) fsel = 0; load_detail(); }
    else if (k == KEY_UP) { if (fsel > 0) fsel--; load_detail(); }
    else if (k == KEY_PGUP) { fsel -= rows; if (fsel < 0) fsel = 0; load_detail(); }
    else if (k == KEY_PGDN) { fsel += rows; if (fsel >= fcnt) fsel = fcnt - 1; load_detail(); }
    else if (k == KEY_HOME) { fsel = fcnt > 0 ? 0 : -1; load_detail(); }
    else if (k == KEY_END) { fsel = fcnt - 1; load_detail(); }
    else if (k == 'r' || k == 'R') { refresh(); load_detail(); }
    else if (k == KEY_DEL) { do_trash(); }
    else if (k == '\b') { do_up(); return; }
    else if (k == '\n') { do_open(); return; }
    ensure_visible(rows);
}

int fmwin_id(void) { return fm_id; }

void fmwin_scroll(int d) {
    if (fm_id < 0 || !wm_is_open_as(fm_id, "Files")) return;
    int wx, wy, ww, wh;
    if (!wm_rect(fm_id, &wx, &wy, &ww, &wh)) return;
    int rows = rows_visible(wh - WM_TITLE_H - 1);
    int maxs = fcnt - rows;
    if (maxs < 0) maxs = 0;
    fscroll -= d * 2;
    if (fscroll < 0) fscroll = 0;
    if (fscroll > maxs) fscroll = maxs;
}

int fmwin_open(void) {
    if (fm_id >= 0 && wm_is_open_as(fm_id, "Files")) { wm_focus(fm_id); return fm_id; }
    fm_id = -1;
    view_root = 0;
    cur_prefix[0] = 0;
    new_open = 0;
    reset_view();
    fm_id = wm_open("Files", 40, 52, 720, 438, fm_draw, fm_key, fm_click);
    wm_set_icon(fm_id, UI_ICON_FILES);
    return fm_id;
}
