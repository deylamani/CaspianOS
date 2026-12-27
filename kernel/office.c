/* Caspian Office: Writer (doc.txt), Sheets (sheet.csv), Slides (slides.txt) */
#include <stdint.h>
#include "office.h"
#include "wm.h"
#include "ui.h"
#include "console.h"
#include "fs.h"
#include "keyboard.h"
#include "kstring.h"

#define CAP 16384
#define NS 20
#define SL 320
#define NR 100
#define NC 26
#define CL 32
#define TOP 62                      /* toolbar + status line */

struct text { char *s; int cap, cur; };
static char doc[CAP], slides[NS][SL], cell[NR][NC][CL], io[NR * NC * 8 + CAP];
static struct text dt = { doc, CAP, 0 }, st = { slides[0], SL, 0 };
static int nsl = 1, sli, present, wscroll, follow = 1;
static int sr, sc, top, left, fresh = 1;
static int ids[3] = { -1, -1, -1 }, loaded[3], changed[3], confirm[3];
static const char *msg[3] = { "", "", "" };
static const char *const titles[3] = { "Writer", "Sheets", "Slides" };
static char names[3][24] = { "doc.txt", "sheet.csv", "slides.txt" };
static int naming = -1;

static int len(const char *s) { int n = 0; while (s[n]) n++; return n; }

/* ---------- text editing (Writer and Slides) ---------- */
static int line_start(const char *s, int i) { while (i && s[i - 1] != '\n') i--; return i; }
static int line_end(const char *s, int i) { while (s[i] && s[i] != '\n') i++; return i; }
static int edit(struct text *t, int k) {
    char *s = t->s; int n = len(s), c = t->cur > n ? n : t->cur, a = line_start(s, c), col = c - a, ch = 0;
    if (k == KEY_LEFT) { if (c) c--; }
    else if (k == KEY_RIGHT) { if (c < n) c++; }
    else if (k == KEY_HOME) c = a;
    else if (k == KEY_END) c = line_end(s, c);
    else if (k == KEY_UP && a) { int p = line_start(s, a - 1); c = p + col > a - 1 ? a - 1 : p + col; }
    else if (k == KEY_DOWN && s[line_end(s, c)]) {
        int p = line_end(s, c) + 1, e = line_end(s, p); c = p + col > e ? e : p + col;
    } else if ((k == '\b' && c) || (k == KEY_DEL && c < n)) {
        if (k == '\b') c--;
        for (int i = c; i < n; i++) s[i] = s[i + 1];
        t->cur = c; return 1;
    } else if (k == '\n' || (k >= 32 && k < 127)) ch = k;
    if (ch && n < t->cap - 1) {
        for (int i = n; i >= c; i--) s[i + 1] = s[i];
        s[c] = (char)ch; t->cur = c + 1; return 1;
    }
    t->cur = c; return 0;
}

/* Lay out wrapped text. Draws if draw != 0, returns the number of rows.
   *crow gets the cursor row; *hit gets the index at row hr, column hc. */
static int layout(const char *s, int cur, int cols, int x, int y, int rows, int first,
                  int draw, uint32_t col, int *crow, int hr, int hc, int *hit) {
    int r = 0, c = 0;
    for (int i = 0;; i++) {
        if (s[i] && s[i] != '\n' && s[i] != ' ' && (!i || s[i - 1] == ' ' || s[i - 1] == '\n')) {
            int w = 0; while (s[i + w] && s[i + w] != ' ' && s[i + w] != '\n') w++;
            if (c && c + w > cols && w <= cols) { r++; c = 0; }
        }
        if (c >= cols) { r++; c = 0; }
        if (i == cur && crow) *crow = r;
        if (hit && (r < hr || (r == hr && c <= hc))) *hit = i;
        if (draw && r >= first && r < first + rows) {
            int px = x + c * 8, py = y + (r - first) * 14;
            if (i == cur) console_rect(px, py - 1, 2, 12, 0x3DA5F4);
            if (s[i] && s[i] != '\n') { char g[2] = { s[i], 0 }; ui_text(px + 1, py, g, col, 1); }
        }
        if (!s[i]) return r + 1;
        if (s[i] == '\n') { r++; c = 0; } else c++;
    }
}

/* ---------- spreadsheet formulas, fixed point with 2 decimals ---------- */
static const char *p; static int bad, budget, depth;
static long long expr(void);
static long long value(int r, int c);
static long long chk(long long v) { if (v > 1000000000000LL || v < -1000000000000LL) { bad = 1; return 0; } return v; }
static int up(char c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }
static int ref(int *r, int *c) {
    int col = up(*p) - 'A', row = 0;
    if (col < 0 || col >= NC || p[1] < '0' || p[1] > '9') return 0;
    for (p++; *p >= '0' && *p <= '9'; p++) if (row <= NR) row = row * 10 + *p - '0';
    if (row < 1 || row > NR) return 0;
    *r = row - 1; *c = col; return 1;
}
static long long number(void) {
    long long v = 0;
    while (*p >= '0' && *p <= '9') v = chk(v * 10 + (*p++ - '0'));
    v = chk(v * 100);
    if (*p == '.') { p++; for (int m = 10; *p >= '0' && *p <= '9'; p++, m /= 10) v += (*p - '0') * m; }
    return v;
}
static long long atom(void) {
    while (*p == ' ') p++;
    if (bad || --budget < 0 || ++depth > 40) { bad = 1; return 0; }
    long long v = 0; int r, c, r2, c2;
    if (*p == '-') { p++; v = -atom(); }
    else if (*p == '(') { p++; v = expr(); if (*p == ')') p++; else bad = 1; }
    else if (*p >= '0' && *p <= '9') v = number();
    else {
        static const char *const fn[4] = { "SUM(", "AVG(", "MIN(", "MAX(" };
        int f = -1;
        for (int i = 0; i < 4; i++) {
            int j = 0; while (j < 4 && up(p[j]) == fn[i][j]) j++;
            if (j == 4) f = i;
        }
        if (f >= 0) {
            p += 4;
            if (ref(&r, &c) && *p == ':' && (p++, ref(&r2, &c2)) && *p == ')') {
                p++; int count = 0;
                for (int y = r; y <= r2; y++) for (int x = c; x <= c2; x++) {
                    if (!cell[y][x][0]) continue;
                    long long n = value(y, x);
                    if (f < 2) v = chk(v + n);
                    else if (!count || (f == 2 ? n < v : n > v)) v = n;
                    count++;
                }
                if (f == 1 && count) v /= count;
            } else bad = 1;
        } else if (ref(&r, &c)) v = value(r, c);
        else bad = 1;
    }
    depth--; return v;
}
static long long term(void) {
    long long v = atom();
    for (;;) {
        while (*p == ' ') p++;
        if (*p == '*') { p++; long long b = atom(), m; if (__builtin_mul_overflow(v, b, &m)) bad = 1; else v = chk(m / 100); }
        else if (*p == '/') { p++; long long b = atom(); if (!b) bad = 1; else v = chk(v * 100 / b); }
        else return v;
    }
}
static long long expr(void) {
    long long v = term();
    for (;;) {
        if (*p == '+') { p++; v = chk(v + term()); }
        else if (*p == '-') { p++; v = chk(v - term()); }
        else return v;
    }
}
static long long value(int r, int c) {
    const char *keep = p, *s = cell[r][c]; long long v = 0;
    if (--budget < 0 || ++depth > 40) { bad = 1; return 0; }
    if (*s == '=') { p = s + 1; v = expr(); if (*p) bad = 1; }
    else { int neg = *s == '-'; p = s + neg; if (*p >= '0' && *p <= '9') v = number(); if (neg) v = -v; }
    p = keep; depth--; return v;
}
static void show(int r, int c, char *out) {
    if (cell[r][c][0] != '=') { int i = 0; while ((out[i] = cell[r][c][i])) i++; return; }
    bad = 0; depth = 0; budget = 5000;
    long long v = value(r, c);
    if (bad) { out[0] = 'E'; out[1] = 'R'; out[2] = 'R'; out[3] = 0; return; }
    int n = 0; char d[24]; int m = 0;
    if (v < 0) { out[n++] = '-'; v = -v; }
    long long w = v / 100; int f = (int)(v % 100);
    do { d[m++] = (char)('0' + w % 10); w /= 10; } while (w);
    while (m) out[n++] = d[--m];
    if (f) { out[n++] = '.'; out[n++] = (char)('0' + f / 10); out[n++] = (char)('0' + f % 10); }
    out[n] = 0;
}

/* ---------- files ---------- */
static void save(int a) {
    int n = 0;
    if (a == 0) { while (doc[n]) { io[n] = doc[n]; n++; } }
    else if (a == 2) {
        for (int i = 0; i < nsl; i++) {
            for (int j = 0; slides[i][j]; j++) io[n++] = slides[i][j];
            if (i + 1 < nsl) { memcpy(io + n, "\n---\n", 5); n += 5; }
        }
    } else {
        int last = 0;
        for (int r = 0; r < NR; r++) for (int c = 0; c < NC; c++) if (cell[r][c][0]) last = r + 1;
        for (int r = 0; r < last; r++) for (int c = 0; c < NC; c++) {
            int q = 0;
            for (int j = 0; cell[r][c][j]; j++) if (cell[r][c][j] == ',') q = 1;
            if (n > (int)sizeof(io) - CL - 4) { msg[a] = "Sheet too large to save"; return; }
            if (q) io[n++] = '"';
            for (int j = 0; cell[r][c][j]; j++) io[n++] = cell[r][c][j];
            if (q) io[n++] = '"';
            io[n++] = c == NC - 1 ? '\n' : ',';
        }
    }
    int rc = fs_write(names[a], io, (uint32_t)n);
    msg[a] = rc == FS_OK ? "Saved" : fs_strerror(rc);
    if (rc == FS_OK) changed[a] = 0;
}
static void load(int a) {
    uint32_t got = 0;
    uint32_t max = a == 0 ? CAP - 1 : a == 2 ? NS * SL : sizeof(io) - 1;
    int rc = fs_read(names[a], io, max, &got);
    if (rc != FS_OK) { msg[a] = fs_strerror(rc); return; }
    io[got] = 0; msg[a] = "Opened"; changed[a] = 0;
    if (a == 0) {
        int n = 0; for (uint32_t i = 0; i < got; i++) if (io[i] && io[i] != '\r') doc[n++] = io[i];
        doc[n] = 0; dt.cur = 0; wscroll = 0;
    } else if (a == 2) {
        memset(slides, 0, sizeof(slides)); nsl = 1; sli = 0;
        int n = 0;
        for (uint32_t i = 0; i < got; i++) {
            if (!strncmp(io + i, "\n---\n", 5) && nsl < NS) { nsl++; n = 0; i += 4; }
            else if (n < SL - 1 && io[i] != '\r') slides[nsl - 1][n++] = io[i];
        }
        st.s = slides[0]; st.cur = 0;
    } else {
        memset(cell, 0, sizeof(cell));
        int r = 0, c = 0, n = 0, q = 0;
        for (uint32_t i = 0; i < got && r < NR; i++) {
            char ch = io[i];
            if (ch == '"') q = !q;
            else if (ch == ',' && !q) { c++; n = 0; }
            else if (ch == '\n') { r++; c = 0; n = 0; q = 0; }
            else if (ch != '\r' && c < NC && n < CL - 1) cell[r][c][n++] = ch;
        }
    }
}

/* ---------- drawing ---------- */
static const char *const bar[3][5] = {
    { "Save", "Open", "New" }, { "Save", "Open", "New" }, { "Save", "Open", "+Slide", "-Slide", "Present" }
};
static int which(int id) { for (int i = 0; i < 3; i++) if (ids[i] == id) return i; return 0; }
static void draw_slide(int x, int y, int w, int h, int cursor) {
    console_rect(x, y, w, h, 0xFFFFFF);
    console_rect(x, y, w, 6, 0x3DA5F4);
    const char *s = slides[sli]; int e = line_end(s, 0), cols = (w - 48) / 8;
    char t[40]; int n = 0; while (n < e && n < 39 && n < (w - 32) / 16) { t[n] = s[n]; n++; } t[n] = 0;
    ui_text(x + 20, y + 24, n ? t : "Title", n ? 0x14213D : 0xA0A8B8, 2);
    if (cursor && st.cur <= e) console_rect(x + 20 + (st.cur < n ? st.cur : n) * 16, y + 22, 2, 20, 0x3DA5F4);
    if (s[e]) layout(s + e + 1, cursor ? st.cur - e - 1 : -1, cols, x + 24, y + 62, (h - 70) / 14, 0,
                     1, 0x303848, 0, -1, 0, 0);
    char num[8] = { (char)('0' + (sli + 1) / 10), (char)('0' + (sli + 1) % 10), 0 };
    ui_text(x + w - 30, y + h - 16, num, 0x808898, 1);
}
static void draw(int id, int x, int y, int w, int h) {
    int a = which(id);
    const ui_theme_t *t = ui_theme();
    if (a == 2 && present) { draw_slide(x, y, w, h, 0); return; }
    for (int i = 0; i < 5; i++) if (bar[a][i])
        ui_button(x + 8 + i * 68, y + 6, 62, 26, bar[a][i], i ? UI_BTN_NORMAL : UI_BTN_PRIMARY,
                  ui_hover(x + 8 + i * 68, y + 6, 62, 26));
    int nx = x + 8 + (a == 2 ? 5 : 3) * 68;
    console_rect(nx, y + 6, 130, 26, naming == a ? 0x3DA5F4 : 0x66738A);
    console_rect(nx + 1, y + 7, 128, 24, t->content);
    ui_text_fit(nx + 6, y + 15, 118, names[a], t->text, 1);
    ui_text(x + 10, y + 42, changed[a] == 1 ? "Unsaved changes" : msg[a], t->text_mute, 1);
    int by = y + TOP, bh = h - TOP;
    if (a == 0) {
        int cols = (w - 24) / 8, rows = (bh - 8) / 14, cr = 0;
        if (cols < 1 || rows < 1) return;
        int total = layout(doc, dt.cur, cols, 0, 0, 0, 0, 0, 0, &cr, 0, 0, 0);
        if (follow) { if (cr < wscroll) wscroll = cr; if (cr >= wscroll + rows) wscroll = cr - rows + 1; follow = 0; }
        if (wscroll > total - 1) wscroll = total - 1;
        console_rect(x + 6, by, w - 12, bh - 4, 0xFFFFFF);
        layout(doc, dt.cur, cols, x + 12, by + 6, rows, wscroll, 1, 0x141820, 0, -1, 0, 0);
    } else if (a == 2) {
        draw_slide(x + 12, by + 4, w - 24, bh - 12, 1);
    } else {
        char ref_[8] = { (char)('A' + sc), 0 }; int n = 1;
        if (sr + 1 >= 100) ref_[n++] = '1';
        if (sr + 1 >= 10) ref_[n++] = (char)('0' + (sr + 1) / 10 % 10);
        ref_[n++] = (char)('0' + (sr + 1) % 10); ref_[n] = 0;
        ui_text(x + 10, by + 4, ref_, t->text, 1);
        ui_text_fit(x + 50, by + 4, w - 60, cell[sr][sc], t->text, 1);
        int rows = (bh - 40) / 20, cols = (w - 40) / 80;
        for (int c = 0; c < cols && left + c < NC; c++) {
            char l[2] = { (char)('A' + left + c), 0 };
            ui_text(x + 36 + c * 80 + 36, by + 20, l, t->text_mute, 1);
        }
        for (int r = 0; r < rows && top + r < NR; r++) {
            int ry = by + 32 + r * 20, v = top + r + 1;
            char l[4] = { (char)(v >= 100 ? '1' : ' '), (char)(v >= 10 ? '0' + v / 10 % 10 : ' '), (char)('0' + v % 10), 0 };
            ui_text(x + 8, ry + 6, l, t->text_mute, 1);
            for (int c = 0; c < cols && left + c < NC; c++) {
                int cx = x + 36 + c * 80, on = top + r == sr && left + c == sc;
                console_rect(cx, ry, 80, 20, on ? 0x3DA5F4 : 0xC8D0DC);
                console_rect(cx + 1 + on, ry + 1 + on, 78 - 2 * on, 18 - 2 * on, 0xFFFFFF);
                char out[CL]; show(top + r, left + c, out);
                ui_text_fit(cx + 4, ry + 6, 72, out, 0x141820, 1);
            }
        }
    }
}

/* ---------- input ---------- */
static void see_cell(void) {
    int wx, wy, w = 640, h = 440;
    wm_rect(ids[1], &wx, &wy, &w, &h);
    int rows = (h - WM_TITLE_H - 1 - TOP - 40) / 20, cols = (w - 42) / 80;
    if (sr < top) top = sr;
    if (rows > 0 && sr >= top + rows) top = sr - rows + 1;
    if (sc < left) left = sc;
    if (cols > 0 && sc >= left + cols) left = sc - cols + 1;
}
static void go_slide(int i) { if (i >= 0 && i < nsl) { sli = i; st.s = slides[i]; st.cur = len(st.s); } }
static void button(int a, int b) {
    if (b == 0) { save(a); return; }
    if (b == 1 || (b == 2 && a < 2)) {                 /* Open or New: warn once */
        if (changed[a] == 1 || (changed[a] && confirm[a] != b)) { confirm[a] = b; msg[a] = "Unsaved! Click again to discard"; changed[a] = 2; return; }
        confirm[a] = 0;
        if (b == 1) load(a);
        else {
            if (a == 0) { doc[0] = 0; dt.cur = 0; wscroll = 0; }
            else { memset(cell, 0, sizeof(cell)); sr = sc = top = left = 0; }
            names[a][0] = 0; naming = a; msg[a] = "New: type a file name"; changed[a] = 0;
        }
        return;
    }
    if (b == 2 && nsl < NS) {
        for (int i = nsl; i > sli + 1; i--) memcpy(slides[i], slides[i - 1], SL);
        memset(slides[sli + 1], 0, SL); nsl++; go_slide(sli + 1); changed[a] = 1;
    } else if (b == 3 && nsl > 1) {
        for (int i = sli; i < nsl - 1; i++) memcpy(slides[i], slides[i + 1], SL);
        nsl--; go_slide(sli < nsl ? sli : nsl - 1); changed[a] = 1;
    } else if (b == 4) { present = 1; if (!wm_is_maximized(ids[2])) wm_maximize(ids[2]); }
}
static void click(int id, int lx, int ly) {
    int a = which(id), wx, wy, w, h;
    if (!wm_rect(id, &wx, &wy, &w, &h)) return;
    if (a == 2 && present) { go_slide(sli + 1); return; }
    int nbtn = a == 2 ? 5 : 3, nx = 8 + nbtn * 68;
    naming = -1;
    if (ly >= 6 && ly < 32) {
        if (lx >= nx && lx < nx + 130) naming = a;
        else if (lx >= 8 && lx < nx && (lx - 8) % 68 < 62) button(a, (lx - 8) / 68);
        return;
    }
    if (ly < TOP) return;
    if (a == 0) {
        int hit = dt.cur, hc = (lx - 12) / 8;
        layout(doc, dt.cur, (w - 2 - 24) / 8, 0, 0, 0, 0, 0, 0, 0, wscroll + (ly - TOP - 6) / 14, hc, &hit);
        dt.cur = hit;
    } else if (a == 1 && ly >= TOP + 32 && lx >= 36) {
        int r = top + (ly - TOP - 32) / 20, c = left + (lx - 36) / 80;
        if (r < NR && c < NC) { sr = r; sc = c; fresh = 1; }
    }
}
static void key(int id, int k) {
    int a = which(id);
    if (naming == a) {
        int n = len(names[a]);
        if (k == '\n' || k == 27) naming = -1;
        else if (k == '\b' && n) names[a][n - 1] = 0;
        else if (k > 32 && k < 127 && n < 23) { names[a][n] = (char)k; names[a][n + 1] = 0; }
        return;
    }
    if (k == 19) { save(a); return; }                  /* Ctrl+S */
    if (k == 15) { button(a, 1); return; }             /* Ctrl+O */
    if (a == 0) { if (edit(&dt, k)) changed[a] = 1; follow = 1; return; }
    if (a == 2) {
        if (present) {
            if (k == 27) present = 0;
            else if (k == KEY_LEFT || k == KEY_UP || k == KEY_PGUP) go_slide(sli - 1);
            else go_slide(sli + 1);
        } else if (k == KEY_PGUP) go_slide(sli - 1);
        else if (k == KEY_PGDN) go_slide(sli + 1);
        else if (edit(&st, k)) changed[a] = 1;
        return;
    }
    char *s = cell[sr][sc]; int n = len(s), move = 1;
    if (k == KEY_UP && sr) sr--;
    else if ((k == KEY_DOWN || k == '\n') && sr < NR - 1) sr++;
    else if (k == KEY_LEFT && sc) sc--;
    else if ((k == KEY_RIGHT || k == '\t') && sc < NC - 1) sc++;
    else move = 0;
    if (move) { fresh = 1; see_cell(); return; }
    if (k == KEY_DEL) { s[0] = 0; changed[a] = 1; }
    else if (k == '\b' && n) { s[n - 1] = 0; fresh = 0; changed[a] = 1; }
    else if (k >= 32 && k < 127 && k != '"') {
        if (fresh) { n = 0; fresh = 0; }
        if (n < CL - 1) { s[n] = (char)k; s[n + 1] = 0; changed[a] = 1; }
    }
}
void office_scroll(int id, int d) {
    int a = which(id);
    if (ids[a] != id || !wm_is_open_as(id, titles[a])) return;
    if (a == 0) { wscroll -= d * 3; if (wscroll < 0) wscroll = 0; }
    else if (a == 1) { top -= d * 3; if (top > NR - 5) top = NR - 5; if (top < 0) top = 0; }
    else go_slide(sli - (d > 0 ? 1 : -1));
}
int office_open(int a) {
    if (ids[a] >= 0 && wm_is_open_as(ids[a], titles[a])) { wm_restore(ids[a]); wm_focus(ids[a]); return ids[a]; }
    if (!loaded[a]) { loaded[a] = 1; load(a); if (msg[a][0] != 'O') msg[a] = "New file"; }
    int x, y, w, h; wm_work_area(&x, &y, &w, &h);
    int ww = w < 660 ? w : 660, wh = h < 480 ? h : 480;
    present = 0;
    ids[a] = wm_open(titles[a], x + (w - ww) / 2 + a * 16, y + (h - wh) / 2, ww, wh, draw, key, click);
    if (ids[a] >= 0) wm_set_icon(ids[a], a == 0 ? UI_ICON_NOTEPAD : a == 1 ? UI_ICON_CALC : UI_ICON_PHOTOS);
    return ids[a];
}
