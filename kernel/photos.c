#include <stdint.h>
#include "photos.h"
#include "ui.h"
#include "wm.h"
#include "console.h"
#include "kstring.h"
#include "keyboard.h"
#include "fs.h"

#define PH_MAX_W 480
#define PH_MAX_H 300
#define PH_MAX_FILES 32
#define PH_TOOL 44
#define PH_STATUS 24

static int ph_id = -1;
static uint32_t ph_img[PH_MAX_W * PH_MAX_H];
static uint32_t ph_tmp[PH_MAX_W * PH_MAX_H];
static uint8_t ph_buf[1 << 20];
static int ph_w, ph_h;
static char ph_files[PH_MAX_FILES][48];
static int ph_fcnt, ph_sel;
static char ph_err[80];
static char ph_dims[24];
static int ph_have;

static void ph_scpy(char *d, const char *s, int max) {
    int i = 0; while (s[i] && i < max - 1) { d[i] = s[i]; i++; } d[i] = 0;
}

static int ph_ends_ppm(const char *n) {
    size_t l = strlen(n);
    if (l < 5) return 0;
    const char *e = n + l - 4;
    return e[0] == '.' && (e[1] == 'p' || e[1] == 'P') && (e[2] == 'p' || e[2] == 'P') &&
           (e[3] == 'm' || e[3] == 'M');
}

static void ph_scan(void) {
    ph_fcnt = 0;
    const char *n; uint32_t sz;
    for (int i = 0; fs_nth(i, &n, &sz) == 0 && ph_fcnt < PH_MAX_FILES; i++) {
        if (!n || !n[0] || n[0] == '.') continue;
        int slash = 0; for (int k = 0; n[k]; k++) if (n[k] == '/') slash = 1;
        if (slash) continue;
        if (!ph_ends_ppm(n)) continue;
        ph_scpy(ph_files[ph_fcnt], n, 48);
        ph_fcnt++;
    }
    for (int i = 0; i < ph_fcnt; i++) for (int j = i + 1; j < ph_fcnt; j++) {
        if (strcmp(ph_files[i], ph_files[j]) > 0) {
            char t[48]; ph_scpy(t, ph_files[i], 48);
            ph_scpy(ph_files[i], ph_files[j], 48);
            ph_scpy(ph_files[j], t, 48);
        }
    }
}

static int ph_skip_ws(const uint8_t *b, uint32_t n, uint32_t *pos) {
    for (;;) {
        while (*pos < n && (b[*pos] == ' ' || b[*pos] == '\t' || b[*pos] == '\n' || b[*pos] == '\r'))
            (*pos)++;
        if (*pos < n && b[*pos] == '#') {
            while (*pos < n && b[*pos] != '\n') (*pos)++;
            continue;
        }
        return *pos < n;
    }
}

static int ph_read_int(const uint8_t *b, uint32_t n, uint32_t *pos, int *out) {
    if (!ph_skip_ws(b, n, pos)) return 0;
    if (b[*pos] < '0' || b[*pos] > '9') return 0;
    int v = 0;
    while (*pos < n && b[*pos] >= '0' && b[*pos] <= '9') {
        v = v * 10 + (b[*pos] - '0');
        (*pos)++;
        if (v > 100000) return 0;
    }
    *out = v;
    return 1;
}

static void ph_fit(int sw, int sh, int *dw, int *dh) {
    if ((int64_t)sw * PH_MAX_H <= (int64_t)sh * PH_MAX_W) {
        *dh = PH_MAX_H;
        *dw = (int)((int64_t)sw * PH_MAX_H / sh);
    } else {
        *dw = PH_MAX_W;
        *dh = (int)((int64_t)sh * PH_MAX_W / sw);
    }
    if (*dw < 1) *dw = 1;
    if (*dh < 1) *dh = 1;
    if (*dw > PH_MAX_W) *dw = PH_MAX_W;
    if (*dh > PH_MAX_H) *dh = PH_MAX_H;
}

static void ph_load(const char *name) {
    ph_have = 0; ph_w = 0; ph_h = 0; ph_err[0] = 0; ph_dims[0] = 0;
    uint32_t sz = 0;
    if (fs_size(name, &sz) != 0 || sz < 4 || sz > sizeof(ph_buf)) {
        ph_scpy(ph_err, "Could not read image file", 80);
        return;
    }
    if (fs_read(name, ph_buf, sz, NULL) != FS_OK) {
        ph_scpy(ph_err, "Read error", 80);
        return;
    }
    uint32_t pos = 0;
    int p6 = 0;
    if (ph_buf[0] == 'P' && ph_buf[1] == '6') { p6 = 1; pos = 2; }
    else if (ph_buf[0] == 'P' && ph_buf[1] == '3') { p6 = 0; pos = 2; }
    else { ph_scpy(ph_err, "Unsupported image (need PPM P6 or P3)", 80); return; }

    int sw = 0, sh = 0, maxv = 0;
    if (!ph_read_int(ph_buf, sz, &pos, &sw) || !ph_read_int(ph_buf, sz, &pos, &sh) ||
        !ph_read_int(ph_buf, sz, &pos, &maxv)) {
        ph_scpy(ph_err, "Invalid PPM header", 80);
        return;
    }
    if (sw <= 0 || sh <= 0 || sw > 8192 || sh > 8192 || maxv <= 0 || maxv > 255) {
        ph_scpy(ph_err, "Unsupported PPM dimensions or max value", 80);
        return;
    }
    int dw, dh; ph_fit(sw, sh, &dw, &dh);

    if (p6) {
        if (pos < sz && (ph_buf[pos] == ' ' || ph_buf[pos] == '\t' || ph_buf[pos] == '\n' || ph_buf[pos] == '\r')) {
            if (ph_buf[pos] == '\r' && pos + 1 < sz && ph_buf[pos + 1] == '\n') pos += 2;
            else pos++;
        }
        if ((uint64_t)pos + (uint64_t)sw * (uint64_t)sh * 3ull > sz) {
            ph_scpy(ph_err, "Truncated PPM image data", 80);
            return;
        }
        const uint8_t *base = ph_buf + pos;
        for (int y = 0; y < dh; y++) {
            int sy = (int)((int64_t)y * sh / dh);
            for (int x = 0; x < dw; x++) {
                int sx = (int)((int64_t)x * sw / dw);
                const uint8_t *q = base + ((size_t)sy * (size_t)sw + (size_t)sx) * 3;
                ph_img[y * PH_MAX_W + x] = ((uint32_t)q[0] << 16) | ((uint32_t)q[1] << 8) | q[2];
            }
        }
    } else {
        if ((int64_t)sw * sh > PH_MAX_W * PH_MAX_H) {
            ph_scpy(ph_err, "ASCII PPM too large (max 480x300)", 80);
            return;
        }
        for (int i = 0; i < sw * sh; i++) {
            int r, g, b;
            if (!ph_read_int(ph_buf, sz, &pos, &r) || !ph_read_int(ph_buf, sz, &pos, &g) ||
                !ph_read_int(ph_buf, sz, &pos, &b)) {
                ph_scpy(ph_err, "Truncated PPM image data", 80);
                return;
            }
            if (r > 255) r = 255;
            if (g > 255) g = 255;
            if (b > 255) b = 255;
            ph_tmp[i] = ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
        }
        for (int y = 0; y < dh; y++) {
            int sy = (int)((int64_t)y * sh / dh);
            for (int x = 0; x < dw; x++) {
                int sx = (int)((int64_t)x * sw / dw);
                ph_img[y * PH_MAX_W + x] = ph_tmp[sy * sw + sx];
            }
        }
    }
    ph_w = dw; ph_h = dh; ph_have = 1;
    char wb[12], hb[12];
    int wn = ui_itoa(sw, wb), hn = ui_itoa(sh, hb);
    (void)wn; (void)hn;
    int p = 0;
    for (int i = 0; wb[i] && p < 20; i++) ph_dims[p++] = wb[i];
    ph_dims[p++] = ' ';
    ph_dims[p++] = 'x';
    ph_dims[p++] = ' ';
    for (int i = 0; hb[i] && p < 23; i++) ph_dims[p++] = hb[i];
    ph_dims[p] = 0;
}

static void ph_select(int idx) {
    if (ph_fcnt <= 0) { ph_sel = 0; ph_have = 0; return; }
    while (idx < 0) idx += ph_fcnt;
    idx %= ph_fcnt;
    ph_sel = idx;
    ph_load(ph_files[ph_sel]);
}

static void ph_refresh(void) {
    char cur[48]; cur[0] = 0;
    if (ph_fcnt > 0 && ph_sel < ph_fcnt) ph_scpy(cur, ph_files[ph_sel], 48);
    ph_scan();
    if (ph_fcnt <= 0) { ph_sel = 0; ph_have = 0; return; }
    int found = -1;
    if (cur[0]) for (int i = 0; i < ph_fcnt; i++) if (!strcmp(ph_files[i], cur)) { found = i; break; }
    ph_select(found >= 0 ? found : (ph_sel < ph_fcnt ? ph_sel : 0));
}

void photos_scroll(int d) {
    if (ph_id < 0 || !wm_is_open_as(ph_id, "Photos") || ph_fcnt <= 1) return;
    ph_select(ph_sel + (d > 0 ? -1 : 1));
}

static void ph_draw(int id, int x, int y, int w, int h) {
    (void)id;
    const ui_theme_t *t = ui_theme();

    console_rect(x, y, w, PH_TOOL, t->content2);
    console_rect(x, y + PH_TOOL - 1, w, 1, t->border);
    int by = y + 7;
    ui_button(x + 10, by, 62, 30, "Prev", UI_BTN_NORMAL, ui_hover(x + 10, by, 62, 30));
    ui_button(x + 78, by, 62, 30, "Next", UI_BTN_NORMAL, ui_hover(x + 78, by, 62, 30));
    ui_button(x + 146, by, 74, 30, "Reload", UI_BTN_SOFT, ui_hover(x + 146, by, 74, 30));
    if (ph_fcnt > 0 && ph_sel < ph_fcnt)
        ui_text_fit(x + 234, y + 16, w - 248, ph_files[ph_sel], t->text, 2);
    else
        ui_text(x + 234, y + 16, "No images", t->text_mute, 2);

    int ay = y + PH_TOOL, ah = h - PH_TOOL - PH_STATUS;
    console_rect(x, ay, w, ah, t->well);

    if (ph_have) {
        int ox = x + (w - ph_w) / 2;
        int oy = ay + (ah - ph_h) / 2;
        if (ox < x) ox = x;
        if (oy < ay) oy = ay;
        console_blit_region(ph_img, PH_MAX_W, ox, oy, ph_w, ph_h);
        console_rect_alpha(ox - 1, oy - 1, ph_w + 2, 1, 0x000000, 80);
        console_rect_alpha(ox - 1, oy + ph_h, ph_w + 2, 1, 0x000000, 80);
        console_rect_alpha(ox - 1, oy, 1, ph_h, 0x000000, 80);
        console_rect_alpha(ox + ph_w, oy, 1, ph_h, 0x000000, 80);
    } else {
        int cx = x + w / 2, cy = ay + ah / 2;
        ui_icon_c(UI_ICON_PHOTOS, cx, cy - 46, 64);
        if (ph_err[0]) {
            ui_text_fit_c(cx, cy + 10, w - 40, ph_err, t->danger_text, 2);
            ui_text_c(cx, cy + 40, "Photos reads PPM images (P6 and P3)", t->text_mute, 1);
        } else {
            ui_text_c(cx, cy + 10, "No images yet", t->text, 2);
            ui_text_c(cx, cy + 38, "Open Paint, draw something and click Save", t->text_dim, 1);
            ui_text_c(cx, cy + 56, "Images are read from .ppm files on the desktop", t->text_mute, 1);
        }
    }

    int sy = y + h - PH_STATUS;
    console_rect(x, sy, w, PH_STATUS, t->content2);
    console_rect(x, sy, w, 1, t->border);
    if (ph_fcnt > 0) {
        char lb[64]; int p = 0;
        int idx = ph_sel + 1;
        char nb[8]; int n = ui_itoa(idx, nb);
        for (int i = 0; i < n; i++) lb[p++] = nb[i];
        lb[p++] = ' '; lb[p++] = '/'; lb[p++] = ' ';
        n = ui_itoa(ph_fcnt, nb);
        for (int i = 0; i < n; i++) lb[p++] = nb[i];
        const char *s2 = "   |   Mouse wheel or arrows to browse";
        while (*s2) lb[p++] = *s2++;
        lb[p] = 0;
        ui_text(x + 14, sy + 8, lb, t->text_dim, 1);
        if (ph_dims[0]) ui_text_r(x + w - 14, sy + 8, ph_dims, t->text_mute, 1);
    } else {
        ui_text(x + 14, sy + 8, "Photos  |  PPM viewer", t->text_mute, 1);
    }
}

static void ph_click(int id, int lx, int ly) {
    (void)id;
    int wx, wy, ww, wh;
    if (!wm_rect(ph_id, &wx, &wy, &ww, &wh)) return;
    (void)ww;
    if (ly < PH_TOOL && ly >= 7 && ly < 37) {
        if (lx >= 10 && lx < 72) { if (ph_fcnt > 1) ph_select(ph_sel - 1); return; }
        if (lx >= 78 && lx < 140) { if (ph_fcnt > 1) ph_select(ph_sel + 1); return; }
        if (lx >= 146 && lx < 220) { ph_refresh(); return; }
    }
}

static void ph_key(int id, int k) {
    (void)id;
    if (k == KEY_LEFT) { if (ph_fcnt > 1) ph_select(ph_sel - 1); }
    else if (k == KEY_RIGHT) { if (ph_fcnt > 1) ph_select(ph_sel + 1); }
    else if (k == 'r' || k == 'R') ph_refresh();
}

int photos_id(void) { return ph_id; }

int photos_open(void) {
    if (ph_id >= 0 && wm_is_open_as(ph_id, "Photos")) { wm_focus(ph_id); return ph_id; }
    ph_id = -1;
    ph_scan();
    ph_sel = 0;
    if (ph_fcnt > 0) ph_load(ph_files[0]);
    else { ph_have = 0; ph_err[0] = 0; }
    ph_id = wm_open("Photos", 340, 140, 620, 470, ph_draw, ph_key, ph_click);
    wm_set_icon(ph_id, UI_ICON_PHOTOS);
    return ph_id;
}
