/* Caspian Nano: a small nano-style full-screen text editor (not GNU Nano). */
#include <stdint.h>
#include <stddef.h>
#include "nano.h"
#include "console.h"
#include "keyboard.h"
#include "fs.h"
#include "heap.h"
#include "kstring.h"
#include "version.h"

#define EDIT_MAX 131072          /* 128 KiB per buffer for now */
#define CUT_MAX  4096
#define NAVY     0x0B1F3A

static char *buf;
static int len, cur, want, top, left, modified, has_name;
static char name[40];
static char cutbuf[CUT_MAX];
static int cutlen;
static char msg[80];
static int cols, rows, trows;

struct hk { const char *key, *label; };

/* ---- small helpers ---- */
static void msg_set(const char *s) { int p = 0; while (*s && p < 78) msg[p++] = *s++; msg[p] = 0; }
static void msg_num(const char *a, uint32_t n, const char *b) {
    char t[12]; int l = 0, p = 0;
    if (!n) t[l++] = '0';
    while (n) { t[l++] = (char)('0' + n % 10); n /= 10; }
    while (*a && p < 60) msg[p++] = *a++;
    while (l) msg[p++] = t[--l];
    while (*b && p < 78) msg[p++] = *b++;
    msg[p] = 0;
}
static int app_s(char *d, int p, const char *s) { while (*s) d[p++] = *s++; return p; }
static int app_n(char *d, int p, uint32_t n) {
    char t[12]; int l = 0;
    if (!n) t[l++] = '0';
    while (n) { t[l++] = (char)('0' + n % 10); n /= 10; }
    while (l) d[p++] = t[--l];
    return p;
}
static int getkey_wait(void) { int k; while ((k = kb_getkey()) < 0) __asm__ volatile("hlt"); return k; }

static int line_start(int p) { while (p > 0 && buf[p - 1] != '\n') p--; return p; }
static int line_end(int p)   { while (p < len && buf[p] != '\n') p++; return p; }
static void set_want(void)   { want = cur - line_start(cur); }

/* ---- drawing ---- */
static void put(int c, int r, char ch, uint32_t fg, uint32_t bg) { console_cell(c, r, ch, fg, bg); }
static void fill_row(int r, uint32_t fg, uint32_t bg) { for (int c = 0; c < cols; c++) put(c, r, ' ', fg, bg); }
static void text_at(int c, int r, const char *s, uint32_t fg, uint32_t bg) { for (; *s && c < cols; s++, c++) put(c, r, *s, fg, bg); }

static void draw_help(int row, const struct hk *h, int n) {
    fill_row(row, COL_FG, NAVY);
    int c = 1;
    for (int i = 0; i < n; i++) {
        text_at(c, row, h[i].key, NAVY, COL_FG);   c += (int)strlen(h[i].key) + 1;
        text_at(c, row, h[i].label, COL_FG, NAVY); c += (int)strlen(h[i].label) + 2;
    }
}

static void render(void) {
    int cl = 0;
    for (int i = 0; i < cur; i++) if (buf[i] == '\n') cl++;
    int ls = line_start(cur), cc = cur - ls;
    if (cl < top) top = cl;
    if (cl >= top + trows) top = cl - trows + 1;
    if (cc < left) left = cc >= cols ? cc - cols + 1 : 0;
    if (cc >= left + cols) left = cc - cols + 1;

    /* header */
    fill_row(0, NAVY, COL_ACCENT);
    text_at(1, 0, "Caspian Nano " CASPIAN_VERSION, NAVY, COL_ACCENT);
    char title[64]; int tp = app_s(title, 0, has_name ? name : "New Buffer");
    if (modified) tp = app_s(title, tp, "  [Modified]");
    title[tp] = 0;
    text_at(24, 0, title, NAVY, COL_ACCENT);

    /* text area */
    int p = 0;
    for (int i = 0; i < top && p <= len; i++) p = line_end(p) + 1;
    for (int r = 0; r < trows; r++) {
        int valid = p <= len;
        int le = valid ? line_end(p) : 0;
        for (int c = 0; c < cols; c++) {
            char ch = ' ';
            int idx = p + left + c;
            if (valid && idx < le) { ch = buf[idx]; if (ch == '\t') ch = '>'; }
            put(c, 1 + r, ch, COL_FG, NAVY);
        }
        if (valid) p = le + 1;
    }

    /* block cursor */
    char under = ' ';
    if (cur < len && buf[cur] != '\n') { under = buf[cur]; if (under == '\t') under = '>'; }
    put(cc - left, 1 + cl - top, under, NAVY, COL_FG);

    /* status line */
    int srow = trows + 1;
    fill_row(srow, COL_FG, NAVY);
    text_at(1, srow, msg, COL_WARN, NAVY);
    char info[48]; int ip = 0;
    ip = app_s(info, ip, "Ln "); ip = app_n(info, ip, (uint32_t)cl + 1);
    ip = app_s(info, ip, ", Col "); ip = app_n(info, ip, (uint32_t)cc + 1);
    ip = app_s(info, ip, "  "); ip = app_n(info, ip, (uint32_t)len); ip = app_s(info, ip, " B");
    info[ip] = 0;
    text_at(cols - ip - 1, srow, info, COL_FG, NAVY);

    static const struct hk h1[] = { {"^O","Save"}, {"^X","Exit"}, {"^W","Search"}, {"^K","Cut"}, {"^U","Paste"} };
    static const struct hk h2[] = { {"^A","Line start"}, {"^E","Line end"}, {"^Y","Page up"}, {"^V","Page down"} };
    draw_help(rows - 2, h1, 5);
    draw_help(rows - 1, h2, 4);
}

/* ---- prompts (drawn on the status line) ---- */
static int prompt_line(const char *label, char *out, int max) {
    int n = 0, srow = trows + 1, lw = (int)strlen(label);
    out[0] = 0;
    for (;;) {
        fill_row(srow, COL_FG, NAVY);
        text_at(1, srow, label, COL_ACCENT, NAVY);
        text_at(1 + lw, srow, out, COL_FG, NAVY);
        put(1 + lw + n, srow, ' ', NAVY, COL_FG);
        int k = getkey_wait();
        if (k == '\n') return 1;
        if (k == 27 || k == 3) return 0;
        if (k == '\b') { if (n) out[--n] = 0; }
        else if (k >= 32 && k < 127 && n < max - 1) { out[n++] = (char)k; out[n] = 0; }
    }
}
static int prompt_yn(const char *q) {           /* 1 yes, 0 no, -1 cancel */
    int srow = trows + 1;
    fill_row(srow, COL_FG, NAVY);
    text_at(1, srow, q, COL_WARN, NAVY);
    for (;;) {
        int k = getkey_wait();
        if (k == 'y' || k == 'Y') return 1;
        if (k == 'n' || k == 'N') return 0;
        if (k == 27 || k == 3) return -1;
    }
}

/* ---- editing ---- */
static int insert_bytes(const char *s, int n) {
    if (len + n > EDIT_MAX) { msg_set("Buffer full (128 KiB limit)"); return -1; }
    memmove(buf + cur + n, buf + cur, (size_t)(len - cur));
    memcpy(buf + cur, s, (size_t)n);
    cur += n; len += n; modified = 1;
    return 0;
}
static void delete_range(int a, int b) {
    memmove(buf + a, buf + b, (size_t)(len - b));
    len -= b - a; modified = 1;
}
static void move_up(void) {
    int ls = line_start(cur);
    if (!ls) return;
    int ps = line_start(ls - 1), plen = ls - 1 - ps;
    cur = ps + (want < plen ? want : plen);
}
static void move_down(void) {
    int le = line_end(cur);
    if (le >= len) return;
    int ns = le + 1, nlen = line_end(ns) - ns;
    cur = ns + (want < nlen ? want : nlen);
}
static int save(void) {                          /* 0 on success */
    if (!has_name) {
        char n[40];
        if (!prompt_line("File name to write: ", n, 33) || !n[0]) { msg_set("Cancelled"); return -1; }
        memcpy(name, n, strlen(n) + 1);
        has_name = 1;
    }
    int rc = fs_write(name, buf, (uint32_t)len);
    if (rc) { msg_set(fs_strerror(rc)); if (rc == FS_ERR_BADNAME) has_name = 0; return -1; }
    modified = 0;
    msg_num("Wrote ", (uint32_t)len, " bytes");
    return 0;
}
static void do_search(void) {
    char q[48];
    if (!prompt_line("Search: ", q, sizeof q) || !q[0]) { msg_set("Cancelled"); return; }
    int ql = (int)strlen(q);
    for (int i = cur + 1; i + ql <= len; i++)
        if (!memcmp(buf + i, q, (size_t)ql)) { cur = i; set_want(); msg_set("Found"); return; }
    for (int i = 0; i <= cur && i + ql <= len; i++)
        if (!memcmp(buf + i, q, (size_t)ql)) { cur = i; set_want(); msg_set("Found (wrapped)"); return; }
    msg_set("Not found");
}
static void do_cut(void) {
    int ls = line_start(cur), le = line_end(cur);
    int end = le < len ? le + 1 : le;
    int n = end - ls;
    if (!n) return;
    if (n > CUT_MAX) { msg_set("Line too long to cut"); return; }
    memcpy(cutbuf, buf + ls, (size_t)n); cutlen = n;
    delete_range(ls, end);
    cur = ls; if (cur > len) cur = len;
    set_want();
}

int nano_edit(const char *file) {
    console_dims(&cols, &rows);
    if (rows < 10 || cols < 40) return FS_ERR_SPACE;
    trows = rows - 4;
    buf = kmalloc(EDIT_MAX + 1);
    if (!buf) return FS_ERR_SPACE;
    len = cur = want = top = left = modified = has_name = 0;
    msg[0] = 0;
    if (file) {
        if (strlen(file) >= sizeof name) { kfree(buf); return FS_ERR_BADNAME; }
        memcpy(name, file, strlen(file) + 1);
        has_name = 1;
        uint32_t sz = 0;
        int rc = fs_size(file, &sz);
        if (rc == FS_OK) {
            if (sz > EDIT_MAX) { kfree(buf); return FS_ERR_TOOBIG; }
            if (sz) { rc = fs_read(file, buf, sz, NULL); if (rc) { kfree(buf); return rc; } }
            len = (int)sz;
        } else if (rc == FS_ERR_NOTFOUND) msg_set("New file");
        else { kfree(buf); return rc; }
    }
    console_cursor(0);
    console_clear();

    for (;;) {
        render();
        int k = getkey_wait();
        msg[0] = 0;
        if (k == '\n') { insert_bytes("\n", 1); set_want(); }
        else if (k == '\b') { if (cur > 0) { delete_range(cur - 1, cur); cur--; set_want(); } }
        else if (k == KEY_DEL) { if (cur < len) delete_range(cur, cur + 1); }
        else if (k == '\t') { insert_bytes("    ", 4); set_want(); }
        else if (k >= 32 && k < 127) { char c = (char)k; insert_bytes(&c, 1); set_want(); }
        else if (k == KEY_LEFT)  { if (cur > 0) cur--; set_want(); }
        else if (k == KEY_RIGHT) { if (cur < len) cur++; set_want(); }
        else if (k == KEY_UP)    move_up();
        else if (k == KEY_DOWN)  move_down();
        else if (k == KEY_HOME || k == 1) { cur = line_start(cur); set_want(); }
        else if (k == KEY_END  || k == 5) { cur = line_end(cur); set_want(); }
        else if (k == KEY_PGUP || k == 25) { for (int i = 0; i < trows - 1; i++) move_up(); }
        else if (k == KEY_PGDN || k == 22) { for (int i = 0; i < trows - 1; i++) move_down(); }
        else if (k == 15) save();                       /* ^O */
        else if (k == 11) do_cut();                     /* ^K */
        else if (k == 21) { if (cutlen) { insert_bytes(cutbuf, cutlen); set_want(); } }   /* ^U */
        else if (k == 23) do_search();                  /* ^W */
        else if (k == 24) {                             /* ^X */
            if (modified) {
                render();
                int r = prompt_yn("Save modified buffer? (Y = save, N = discard, Esc = cancel)");
                if (r < 0) continue;
                if (r == 1 && save() != 0) continue;
            }
            break;
        }
    }
    kfree(buf);
    console_cursor(1);
    console_clear();
    return 0;
}
