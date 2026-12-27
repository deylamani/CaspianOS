#include <stdint.h>
#include "notepad.h"
#include "ui.h"
#include "wm.h"
#include "console.h"
#include "kstring.h"
#include "keyboard.h"
#include "fs.h"
#include "pit.h"

#define NP_BUFSZ 2048
#define NP_TOOL_H 44
#define NP_STATUS_H 24
#define NP_LINE_H 16
#define NP_CHAR_W 16
#define NP_EDIT_PADY 8
static char nbuf[NP_BUFSZ];
static int nlen, ncur, nscroll, ndirty;
static char nfname[64];
static int np_id = -1;
static int np_rows = 20;
static int np_prompt;
static char np_pbuf[64];
static int np_plen;
static char np_error[72];
static int np_readonly;

static void set_name(const char *s) {
    int i = 0; while (s[i] && i < 63) { nfname[i] = s[i]; i++; } nfname[i] = 0;
}
static void clear_buf(void) {
    nlen = 0; ncur = 0; nscroll = 0; ndirty = 0; nfname[0] = 0; nbuf[0] = 0;
    np_error[0] = 0; np_readonly = 0;
}
static void np_load(const char *name) {
    clear_buf();
    if (!name || !name[0]) return;
    set_name(name);
    uint32_t sz = 0;
    if (fs_size(name, &sz) == 0 && sz > 0) {
        if (sz >= NP_BUFSZ) {
            np_readonly = 1;
            const char *msg = "File is 2048 bytes or larger; opened read-only.";
            int p = 0;
            while (msg[p] && p < (int)sizeof(np_error) - 1) {
                np_error[p] = msg[p];
                p++;
            }
            np_error[p] = 0;
            return;
        }
        if (fs_read(name, (uint8_t *)nbuf, sz, NULL) != FS_OK) {
            np_readonly = 1;
            const char *msg = "Could not read this file.";
            int p = 0;
            while (msg[p] && p < (int)sizeof(np_error) - 1) {
                np_error[p] = msg[p];
                p++;
            }
            np_error[p] = 0;
            return;
        }
        nbuf[sz] = 0; nlen = (int)sz; ncur = nlen;
    }
}
static void np_save(void) {
    if (!nfname[0]) { np_prompt = 1; np_plen = 0; np_pbuf[0] = 0; return; }
    if (np_readonly) return;
    int rc = fs_write(nfname, nbuf, (uint32_t)nlen);
    if (rc == FS_OK) {
        ndirty = 0;
        np_error[0] = 0;
    } else {
        int p = 0; const char *msg = fs_strerror(rc);
        while (msg[p] && p < (int)sizeof(np_error) - 1) {
            np_error[p] = msg[p];
            p++;
        }
        np_error[p] = 0;
    }
}
static void open_prompt(void) { np_prompt = 1; np_plen = 0; np_pbuf[0] = 0; }
static int line_col(int *col) {
    int line = 0, c = 0;
    for (int i = 0; i < ncur; i++) {
        if (nbuf[i] == '\n') { line++; c = 0; } else c++;
    }
    *col = c;
    return line;
}
static int total_lines(void) {
    int lines = 1;
    for (int i = 0; i < nlen; i++) if (nbuf[i] == '\n') lines++;
    return lines;
}
static void fix_scroll(void) {
    int col; int row = line_col(&col);
    if (row < nscroll) nscroll = row;
    if (row >= nscroll + np_rows) nscroll = row - np_rows + 1;
    if (nscroll < 0) nscroll = 0;
}
static void app_s(char *b, int *p, const char *s) { while (*s) b[(*p)++] = *s++; }
static void app_n(char *b, int *p, int v) {
    char t[12]; int n = 0;
    if (v == 0) { b[(*p)++] = '0'; return; }
    while (v) { t[n++] = (char)('0' + v % 10); v /= 10; }
    while (n) b[(*p)++] = t[--n];
}

static int gutter_w(int lines) {
    int digits = 1;
    while (lines >= 10) { lines /= 10; digits++; }
    if (digits < 2) digits = 2;
    return 18 + digits * 8;
}

static void modal_geom(int w, int h, int *mx, int *my) {
    int mw = 380, mh = 156;
    *mx = (w - mw) / 2;
    *my = (h - mh) / 2;
}

static void np_draw(int id, int x, int y, int w, int h) {
    (void)id;
    const ui_theme_t *t = ui_theme();

    /* toolbar */
    console_rect(x, y, w, NP_TOOL_H, t->content2);
    console_rect(x, y + NP_TOOL_H - 1, w, 1, t->border);
    int tb_y = y + 6, tb_h = 32;
    int bx = x + 10;
    int b1x = bx, b2x = bx + 64 + 6, b3x = bx + 64 + 72 + 12;
    ui_button(b1x, tb_y, 64, tb_h, "New", UI_BTN_SOFT, ui_hover(b1x, tb_y, 64, tb_h));
    ui_button(b2x, tb_y, 72, tb_h, "Save", UI_BTN_SOFT, ui_hover(b2x, tb_y, 72, tb_h));
    ui_button(b3x, tb_y, 96, tb_h, "Save As", UI_BTN_SOFT, ui_hover(b3x, tb_y, 96, tb_h));
    int name_x = b3x + 96 + 16;
    int name_avail = x + w - 14 - name_x - 76;
    if (name_avail > 40) {
        if (ndirty) {
            int dx = name_x;
            console_circle(dx + 4, y + NP_TOOL_H / 2, 3, t->warn);
            name_x += 14; name_avail -= 14;
        }
        ui_icon(UI_ICON_DOC, name_x, y + 10, 24);
        name_x += 30; name_avail -= 30;
        if (name_avail > 20) {
            ui_text_fit(name_x, y + 18, name_avail, nfname[0] ? nfname : "Untitled",
                        nfname[0] ? t->text : t->text_mute, 1);
        }
    }
    if (np_error[0])
        ui_text_fit(x + 150, y + 18, w - 164, np_error, t->danger_text, 1);
    else
        ui_text_r(x + w - 14, y + 18, np_readonly ? "READ ONLY" :
                  (ndirty ? "MODIFIED" : "SAVED"),
                  np_readonly ? t->warn : (ndirty ? t->warn : t->success_text), 1);

    /* editor geometry */
    int ey = y + NP_TOOL_H;
    int eh = h - NP_TOOL_H - NP_STATUS_H;
    int lines = total_lines();
    int gw = gutter_w(lines);
    np_rows = (eh - 2 * NP_EDIT_PADY) / NP_LINE_H;
    if (np_rows < 2) np_rows = 2;

    console_rect(x, ey, w, eh, t->well);
    console_rect(x, ey, gw, eh, ui_mix(t->well, t->surface2, 110));
    console_rect(x + gw - 1, ey, 1, eh, t->border);

    int lcol; int lrow = line_col(&lcol);
    /* active line highlight */
    if (lrow >= nscroll && lrow < nscroll + np_rows) {
        int hy = ey + NP_EDIT_PADY + (lrow - nscroll) * NP_LINE_H;
        console_rect(x + gw, hy, w - gw - 14, NP_LINE_H, ui_mix(t->well, t->accent, t->dark ? 26 : 20));
    }

    int cols = (w - gw - 26) / NP_CHAR_W;
    if (cols < 4) cols = 4;
    int row = 0, col = 0, cxp = -1, cyp = -1;
    for (int i = 0; i <= nlen; i++) {
        if (i == ncur) { cxp = col; cyp = row; }
        if (i == nlen) break;
        if (nbuf[i] == '\n') { row++; col = 0; continue; }
        if (row >= nscroll && row < nscroll + np_rows && col < cols) {
            int px = x + gw + 8 + col * NP_CHAR_W;
            int py = ey + NP_EDIT_PADY + (row - nscroll) * NP_LINE_H;
            char ch = nbuf[i];
            if (ch == '\t') ch = ' ';
            if (ch != ' ' && ch != '\r') console_glyph_soft(px, py, ch, t->text, 2);
        }
        col++;
    }

    /* gutter numbers */
    int first = nscroll, last = nscroll + np_rows;
    if (last > lines) last = lines;
    for (int r = first; r < last; r++) {
        char nb[8]; int p = ui_itoa(r + 1, nb);
        (void)p;
        int py = ey + NP_EDIT_PADY + (r - nscroll) * NP_LINE_H;
        ui_text_r(x + gw - 8, py, nb, r == lrow ? t->accent_hi : t->text_mute, 2);
    }

    /* caret */
    if (!np_prompt && cyp >= nscroll && cyp < nscroll + np_rows) {
        int cxx = cxp < 0 ? 0 : cxp;
        if (cxx > cols) cxx = cols;
        int px = x + gw + 8 + cxx * NP_CHAR_W;
        int py = ey + NP_EDIT_PADY + (cyp - nscroll) * NP_LINE_H;
        /* steady thin caret; typing feedback stays visible between redraws */
        console_round(px - 1, py + 1, 2, 14, 1, t->accent);
    }

    /* vertical scrollbar */
    if (lines > np_rows) {
        int track_x = x + w - 8, track_y = ey + 6, track_h = eh - 12;
        console_round(track_x, track_y, 4, track_h, 2, t->surface2);
        int thumb_h = track_h * np_rows / lines; if (thumb_h < 20) thumb_h = 20;
        int maxs = lines - np_rows;
        int thumb_y = track_y + (maxs > 0 ? (track_h - thumb_h) * nscroll / maxs : 0);
        console_round(track_x, thumb_y, 4, thumb_h, 2, t->text_mute);
    }

    /* status bar */
    int sy = y + h - NP_STATUS_H;
    console_rect(x, sy, w, NP_STATUS_H, t->content2);
    console_rect(x, sy, w, 1, t->border);
    char sb[128]; int p = 0;
    app_s(sb, &p, "Ln "); app_n(sb, &p, lrow + 1);
    app_s(sb, &p, "   Col "); app_n(sb, &p, lcol + 1);
    sb[p] = 0;
    ui_text(x + 14, sy + 8, sb, t->text_dim, 1);
    p = 0;
    app_n(sb, &p, nlen);
    app_s(sb, &p, " chars    ");
    if (nfname[0]) app_s(sb, &p, nfname); else app_s(sb, &p, "Untitled");
    app_s(sb, &p, "    CaspianFS");
    sb[p] = 0;
    ui_text_fit_r(x + w - 14, sy + 8, w / 2, sb, t->text_mute, 1);

    /* Save As modal */
    if (np_prompt) {
        console_rect_alpha(x, ey, w, eh, 0x050A12, 120);
        int mx0, my0; modal_geom(w, eh, &mx0, &my0);
        mx0 += x; my0 += ey;
        int mw = 380, mh = 156;
        console_shadow(mx0, my0, mw, mh, 14, 8, 18, t->dark ? 140 : 70);
        console_round(mx0, my0, mw, mh, 14, t->surface);
        console_round_border(mx0, my0, mw, mh, 14, 1, t->border2, 255);
        ui_icon(UI_ICON_DOC, mx0 + 18, my0 + 16, 22);
        ui_text(mx0 + 48, my0 + 22, "Save As", t->text, 2);
        ui_text(mx0 + 20, my0 + 52, "File name", t->text_mute, 1);
        int fx = mx0 + 18, fy = my0 + 68, fw = mw - 36, fh = 36;
        ui_inset(fx, fy, fw, fh, 9, 1);
        if (np_plen == 0) {
            ui_text(fx + 12, fy + 16, "e.g. notes", t->text_mute, 1);
            if ((int)((pit_ticks() / 50) & 1)) console_round(fx + 12, fy + 10, 2, 16, 1, t->text);
        } else {
            ui_text(fx + 12, fy + 10, np_pbuf, t->text, 2);
            if ((int)((pit_ticks() / 50) & 1)) console_round(fx + 12 + np_plen * 16, fy + 10, 2, 16, 1, t->accent);
        }
        int cy = my0 + 112;
        ui_button(mx0 + mw - 20 - 90, cy, 90, 32, "Cancel", UI_BTN_NORMAL, ui_hover(mx0 + mw - 20 - 90, cy, 90, 32));
        ui_button(mx0 + mw - 20 - 90 - 8 - 90, cy, 90, 32, "Save", UI_BTN_PRIMARY, ui_hover(mx0 + mw - 20 - 90 - 8 - 90, cy, 90, 32));
    }
}

static void np_click(int id, int lx, int ly) {
    int wx, wy, ww, wh;
    if (!wm_rect(id, &wx, &wy, &ww, &wh)) return;
    int w = ww - 2, h = wh - WM_TITLE_H - 1;
    int ey = NP_TOOL_H, eh = h - NP_TOOL_H - NP_STATUS_H;
    if (np_prompt) {
        int mx0, my0; modal_geom(w, eh, &mx0, &my0);
        my0 += ey;
        int cy = my0 + 112;
        int cancel_x = mx0 + 380 - 20 - 90;
        int save_x = cancel_x - 8 - 90;
        if (ly >= cy && ly < cy + 32) {
            if (lx >= cancel_x && lx < cancel_x + 90) { np_prompt = 0; return; }
            if (lx >= save_x && lx < save_x + 90) {
                np_prompt = 0;
                if (np_plen > 0) {
                    np_pbuf[np_plen] = 0;
                    /* Save As accepts spaces, but not logical path separators
                     * or control characters. fs_write still performs the
                     * final CaspianFS name validation. */
                    int ok = 1;
                    for (int i = 0; i < np_plen; i++)
                        if ((unsigned char)np_pbuf[i] < 0x20 || np_pbuf[i] == '/' || np_pbuf[i] == ':') ok = 0;
                    if (ok) { set_name(np_pbuf); np_save(); }
                }
                return;
            }
        }
        return;
    }
    if (ly < NP_TOOL_H) {
        if (ly >= 6 && ly < 38) {
            if (lx >= 10 && lx < 74) { clear_buf(); return; }
            if (lx >= 80 && lx < 152) { np_save(); return; }
            if (lx >= 158 && lx < 254) { open_prompt(); return; }
        }
        return;
    }
    if (ly >= h - NP_STATUS_H) return;
    /* click inside text well: place caret */
    int lines = total_lines();
    int gw = gutter_w(lines);
    int rows = (eh - 2 * NP_EDIT_PADY) / NP_LINE_H; if (rows < 1) rows = 1;
    if (lx < gw || lx >= w - 14) return;
    int cols = (w - gw - 26) / NP_CHAR_W; if (cols < 1) cols = 1;
    int row = nscroll + (ly - ey - NP_EDIT_PADY) / NP_LINE_H;
    if (ly - ey < NP_EDIT_PADY) row = nscroll;
    int col = (lx - gw - 8 + 6) / NP_CHAR_W;
    if (col < 0) col = 0;
    if (col > cols) col = cols;
    if (row < 0) row = 0;
    if (row >= lines) row = lines - 1;
    /* walk lines */
    int r = 0, i = 0;
    while (r < row && i < nlen) { if (nbuf[i] == '\n') r++; i++; }
    int start = i;
    while (i < nlen && nbuf[i] != '\n') i++;
    int len = i - start;
    ncur = start + (col < len ? col : len);
    (void)rows;
    fix_scroll();
}

static void np_key(int id, int k) {
    int wx, wy, ww, wh;
    (void)id;
    if (np_prompt) {
        if (k == '\n') {
            np_prompt = 0;
            if (np_plen > 0) {
                np_pbuf[np_plen] = 0;
                int ok = 1;
                for (int i = 0; i < np_plen; i++)
                    if ((unsigned char)np_pbuf[i] < 0x20 || np_pbuf[i] == '/' || np_pbuf[i] == ':') ok = 0;
                if (ok) { set_name(np_pbuf); np_save(); }
            }
            return;
        }
        if (k == 27) { np_prompt = 0; return; }
        if (k == '\b') { if (np_plen > 0) np_pbuf[--np_plen] = 0; return; }
        if (k >= 32 && k < 127 && np_plen < 30) { np_pbuf[np_plen++] = (char)k; np_pbuf[np_plen] = 0; }
        return;
    }
    (void)ww; (void)wh; (void)wx; (void)wy;
    if (k == 19) { np_save(); return; }          /* Ctrl+S */
    if (14 == k) { clear_buf(); return; }        /* Ctrl+N */
    if (k == KEY_LEFT)  { if (ncur > 0) ncur--; fix_scroll(); return; }
    if (k == KEY_RIGHT) { if (ncur < nlen) ncur++; fix_scroll(); return; }
    if (k == KEY_UP) {
        int start = ncur; while (start > 0 && nbuf[start - 1] != '\n') start--;
        int col = ncur - start;
        if (start == 0) return;
        int p = start - 2; while (p >= 0 && nbuf[p] != '\n') p--;
        p++;
        int q = p; while (q < start - 1 && q - p < col) q++;
        ncur = q; fix_scroll(); return;
    }
    if (k == KEY_DOWN) {
        int start = ncur; while (start > 0 && nbuf[start - 1] != '\n') start--;
        int col = ncur - start;
        int e = ncur; while (e < nlen && nbuf[e] != '\n') e++;
        if (e >= nlen) return;
        int p = e + 1;
        int q = p; while (q < nlen && nbuf[q] != '\n' && q - p < col) q++;
        ncur = q; fix_scroll(); return;
    }
    if (k == KEY_HOME) {
        while (ncur > 0 && nbuf[ncur - 1] != '\n') ncur--;
        fix_scroll(); return;
    }
    if (k == KEY_END) {
        while (ncur < nlen && nbuf[ncur] != '\n') ncur++;
        fix_scroll(); return;
    }
    if (np_readonly) return;
    if (k == '\b') {
        if (ncur == 0) return;
        for (int i = ncur - 1; i < nlen - 1; i++) nbuf[i] = nbuf[i + 1];
        ncur--; nlen--; ndirty = 1; fix_scroll(); return;
    }
    if (k == KEY_DEL) {
        if (np_readonly) return;
        if (ncur >= nlen) return;
        for (int i = ncur; i < nlen - 1; i++) nbuf[i] = nbuf[i + 1];
        nlen--; ndirty = 1; return;
    }
    if (k == '\n' || (k >= 32 && k < 127)) {
        if (nlen >= NP_BUFSZ - 1) return;
        for (int i = nlen; i > ncur; i--) nbuf[i] = nbuf[i - 1];
        nbuf[ncur++] = (char)k; nlen++; ndirty = 1; fix_scroll(); return;
    }
}

int notepad_open_file(const char *name) {
    if (np_id >= 0 && wm_is_open_as(np_id, "Notepad")) { wm_focus(np_id); }
    else { np_id = -1; }
    np_load(name);
    np_prompt = 0;
    if (np_id < 0) np_id = wm_open("Notepad", 120, 46, 600, 450, np_draw, np_key, np_click);
    wm_set_icon(np_id, UI_ICON_NOTEPAD);
    return np_id;
}
int notepad_open(void) { return notepad_open_file(""); }

int notepad_id(void) { return np_id; }
void notepad_scroll(int d) {
    if (np_id < 0 || !wm_is_open_as(np_id, "Notepad")) return;
    int lines = total_lines();
    int max = lines - np_rows;
    if (max < 0) max = 0;
    nscroll -= d * 3;
    if (nscroll < 0) nscroll = 0;
    if (nscroll > max) nscroll = max;
}
