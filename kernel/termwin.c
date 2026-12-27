#include <stdint.h>
#include "termwin.h"
#include "ui.h"
#include "wm.h"
#include "console.h"
#include "kstring.h"
#include "keyboard.h"
#include "users.h"
#include "fs.h"
#include "pit.h"

extern int shell_dispatch(const char *cmdline);

#define TCOLS 46
#define TROWS 28
#define MAXROWS 160
#define THIST 16
#define CELL 16
#define PADX 10
#define PADY 8

static char grid[MAXROWS][TCOLS];
static uint32_t gcol_rgb[MAXROWS][TCOLS];
static int grow, gcol;
static int prompt_col;
static int term_id = -1;
static char thist[THIST][128];
static int thist_n, thist_pos;
static int tscroll;
static char input_line[128];
static int input_len;
static int input_start_row, input_start_col, input_rows;

static uint32_t ansi_pal[16];
static uint32_t cur_fg;
static uint32_t win_bg;
static int cur_theme;

static int tstarts(const char *s, const char *pre) {
    while (*pre) { if (*s != *pre) return 0; s++; pre++; }
    return 1;
}
static int teq(const char *a, const char *b) { return !strcmp(a, b); }

static void set_theme(int t) {
    cur_theme = t & 3;
    static const uint32_t pal[4][16] = {
        /* Caspian */
        { 0x0B1322, 0xFF6B6B, 0x4CD97B, 0xF5B93D, 0x3DA5F4, 0xC792EA, 0x2DD4BF, 0xC7D3E4,
          0x5B6F8E, 0xFF8E8E, 0x7BEBA4, 0xFFD479, 0x74BEFF, 0xDDB0FF, 0x6EE7E0, 0xF6FAFF },
        /* Amber */
        { 0x1A0E00, 0xFF6600, 0xFFAA00, 0xFFCC00, 0xFF9900, 0xFF8800, 0xFFBB00, 0xFFEE88,
          0x553300, 0xFF8844, 0xFFCC66, 0xFFDD88, 0xFFAA44, 0xFFBB55, 0xFFEE99, 0xFFF5CC },
        /* Solarized */
        { 0x002B36, 0xDC322F, 0x859900, 0xB58900, 0x268BD2, 0xD33682, 0x2AA198, 0xEEE8D5,
          0x073642, 0xCB4B16, 0x586E75, 0x657B83, 0x839496, 0x6C71C4, 0x93A1A1, 0xFDF6E3 },
        /* Neon */
        { 0x0E1116, 0xF85149, 0x3FB950, 0xD29922, 0x58A6FF, 0xBC8CFF, 0x39D353, 0xC9D1D9,
          0x6E7681, 0xFF7B72, 0x7EE787, 0xE3B341, 0x79C0FF, 0xD2A8FF, 0x56D364, 0xF0F6FC },
    };
    for (int i = 0; i < 16; i++) ansi_pal[i] = pal[cur_theme][i];
    static const uint32_t bgs[4] = { 0x0A1220, 0x1A0E00, 0x002B36, 0x0B1322 };
    win_bg = bgs[cur_theme];
    cur_fg = ansi_pal[15];
}

static void clamp_tscroll(void) {
    int max = grow - (TROWS - 1);
    if (max < 0) max = 0;
    if (tscroll > max) tscroll = max;
    if (tscroll < 0) tscroll = 0;
}
static void shift_rows(void) {
    for (int r = 1; r < MAXROWS; r++)
        for (int c = 0; c < TCOLS; c++) { grid[r-1][c] = grid[r][c]; gcol_rgb[r-1][c] = gcol_rgb[r][c]; }
    for (int c = 0; c < TCOLS; c++) { grid[MAXROWS-1][c] = ' '; gcol_rgb[MAXROWS-1][c] = cur_fg; }
}
static void next_line(void) {
    gcol = 0; grow++;
    if (grow >= MAXROWS) { shift_rows(); grow = MAXROWS - 1; }
    clamp_tscroll();
}

static int esc_state = 0, esc_num = 0;

void term_putc_export(char ch) {
    if (esc_state == 0) {
        if (ch == 0x1b) { esc_state = 1; return; }
    } else if (esc_state == 1) {
        if (ch == '[') { esc_state = 2; esc_num = 0; return; }
        esc_state = 0; return;
    } else {
        if (ch >= '0' && ch <= '9') { esc_num = esc_num * 10 + (ch - '0'); return; }
        if (ch == ';') { esc_num = 0; return; }
        if (ch == 'm') {
            if (esc_num == 0) cur_fg = ansi_pal[15];
            else if (esc_num >= 30 && esc_num <= 37) cur_fg = ansi_pal[esc_num - 30];
            else if (esc_num >= 90 && esc_num <= 97) cur_fg = ansi_pal[esc_num - 90 + 8];
            else if (esc_num == 39) cur_fg = ansi_pal[15];
            esc_state = 0; return;
        }
        esc_state = 0; return;
    }
    if (ch == '\r') return;
    if (ch == '\n') { next_line(); return; }
    if (gcol >= TCOLS) next_line();
    grid[grow][gcol] = ch;
    gcol_rgb[grow][gcol] = cur_fg;
    gcol++;
}

static void term_clear(void) {
    for (int r = 0; r < MAXROWS; r++)
        for (int c = 0; c < TCOLS; c++) { grid[r][c] = ' '; gcol_rgb[r][c] = cur_fg; }
    grow = 0; gcol = 0; prompt_col = 0; tscroll = 0;
    input_len = 0; input_line[0] = 0; input_start_row = 0;
    input_start_col = 0; input_rows = 1;
}
static void term_puts(const char *s, uint32_t col) {
    uint32_t save = cur_fg;
    cur_fg = col;
    while (*s) term_putc_export(*s++);
    cur_fg = save;
}
static void print_prompt(void) {
    const char *u = user_name();
    uint32_t ucol = user_is_root() ? ansi_pal[9] : ansi_pal[10];
    term_puts(u, ucol);
    term_puts("@caspian", ansi_pal[14]);
    term_puts(":", ansi_pal[7]);
    term_puts(user_is_root() ? "# " : "$ ", ucol);
    prompt_col = gcol;
    input_len = 0;
    input_line[0] = 0;
    input_start_row = grow;
    input_start_col = prompt_col;
    input_rows = 1;
    cur_fg = ansi_pal[15];
}

static void term_draw(int id, int x, int y, int w, int h) {
    (void)id;
    const ui_theme_t *t = ui_theme();
    console_rect(x, y, w, h, win_bg);
    /* soft top/bottom inner shadow line */
    console_rect_alpha(x, y, w, 1, 0x000000, 70);
    console_rect_alpha(x, y + h - 1, w, 1, 0xFFFFFF, 18);

    int view_bottom = grow - tscroll;
    int view_top = view_bottom - (TROWS - 1);
    if (view_top < 0) view_top = 0;
    for (int r = view_top; r <= view_bottom; r++) {
        int line = r - view_top;
        if (line < 0 || line >= TROWS) continue;
        int py = y + PADY + line * CELL;
        for (int c = 0; c < TCOLS; c++) {
            char ch = grid[r][c];
            if (ch == ' ' || ch == 0) continue;
            int px = x + PADX + c * CELL;
            if (px + CELL > x + w - 4) break;
            console_glyph_soft(px, py, ch, gcol_rgb[r][c], 2);
        }
    }

    if (tscroll == 0) {
        int cy = y + PADY + (grow - view_top) * CELL;
        if (cy + CELL <= y + h - 2) {
            int cx = x + PADX + gcol * CELL;
            if (cx + CELL <= x + w - 4) {
                int blink = (int)((pit_ticks() / 50) & 1);
                if (blink) {
                    console_round(cx, cy, CELL, CELL, 3, t->accent);
                    char ch = grid[grow][gcol];
                    if (ch && ch != ' ') console_glyph(cx, cy, ch, win_bg, t->accent, 2);
                } else {
                    console_round(cx + 1, cy + CELL - 3, CELL - 2, 2, 1, t->accent);
                }
            }
        }
    } else {
        char sb[24]; int p = 0;
        sb[p++] = '-'; int v = tscroll; char tmp[10]; int n = 0;
        if (v == 0) tmp[n++] = '0';
        while (v) { tmp[n++] = (char)('0' + v % 10); v /= 10; }
        while (n) sb[p++] = tmp[--n];
        const char *more = " lines";
        const char *q = more; while (*q) sb[p++] = *q++;
        sb[p] = 0;
        console_round_alpha(x + w - 86, y + 6, 78, 18, 9, win_bg, 215);
        ui_text_r(x + w - 14, y + 11, sb, t->accent_hi, 1);
    }
}

static void term_click(int id, int lx, int ly) { (void)id; (void)lx; (void)ly; }

static void fill_line_from(const char *s) {
    int n = 0;
    while (s && s[n] && n < (int)sizeof(input_line) - 1) {
        input_line[n] = s[n];
        n++;
    }
    input_line[n] = 0;
    input_len = n;
    /* A command can span several terminal rows. Redraw only the input rows,
     * leaving shell output above them untouched. */
    for (int r = 0; r < input_rows; r++) {
        int first = r == 0 ? input_start_col : 0;
        if (input_start_row + r >= MAXROWS) break;
        for (int c = first; c < TCOLS; c++) {
            grid[input_start_row + r][c] = ' ';
            gcol_rgb[input_start_row + r][c] = ansi_pal[15];
        }
    }
    int first_cap = TCOLS - input_start_col;
    int rows = input_len <= first_cap ? 1 :
        1 + (input_len - first_cap + TCOLS - 1) / TCOLS;
    if (rows < 1) rows = 1;
    if (input_start_row + rows > MAXROWS) rows = MAXROWS - input_start_row;
    if (rows < 1) rows = 1;
    input_rows = rows;
    for (int i = 0; i < input_len; i++) {
        int off = input_start_col + i;
        int row = off / TCOLS, col = off % TCOLS;
        if (input_start_row + row >= MAXROWS) break;
        grid[input_start_row + row][col] = input_line[i];
        gcol_rgb[input_start_row + row][col] = ansi_pal[15];
    }
    int last_off = input_start_col + input_len;
    grow = input_start_row + (last_off / TCOLS);
    gcol = last_off % TCOLS;
    if (input_len == 0) { grow = input_start_row; gcol = input_start_col; }
    if (grow >= MAXROWS) { grow = MAXROWS - 1; gcol = TCOLS - 1; }
}
static void demo_colors(void) {
    for (int i = 0; i < 16; i++) {
        cur_fg = ansi_pal[i];
        term_putc_export('X'); term_putc_export('X'); term_putc_export(' ');
    }
    term_putc_export('\n');
    cur_fg = ansi_pal[15];
}
static void term_ls(void) {
    const char *name; uint32_t sz;
    for (int i = 0; fs_nth(i, &name, &sz) == 0; i++) {
        char sb[16]; int p = 0;
        if (sz == 0) sb[p++] = '0';
        else { char t[12]; int n = 0; uint32_t s = sz; while (s) { t[n++] = '0' + (s % 10); s /= 10; } while (n) sb[p++] = t[--n]; }
        sb[p] = 0;
        term_puts("  ", cur_fg);
        term_puts(sb, ansi_pal[11]);
        term_puts("  ", cur_fg);
        term_puts(name, ansi_pal[14]);
        term_puts("\n", cur_fg);
    }
}

static void term_key(int id, int k) {
    (void)id;
    if (tscroll) tscroll = 0;

    if (k == '\n') {
        char cmd[128]; int n = 0;
        for (int i = 0; i < input_len && n < 127; i++) cmd[n++] = input_line[i];
        cmd[n] = 0;

        if (n > 0 && teq(cmd, "clear")) { term_clear(); print_prompt(); return; }
        if (n > 0 && teq(cmd, "colors")) { demo_colors(); print_prompt(); return; }
        if (n > 0 && teq(cmd, "ls")) { term_ls(); print_prompt(); return; }
        if (n >= 5 && tstarts(cmd, "theme")) {
            int t = 0;
            for (int i = 6; cmd[i] >= '0' && cmd[i] <= '9'; i++) t = t * 10 + (cmd[i] - '0');
            set_theme(t); term_clear(); print_prompt(); return;
        }
        if (n > 0) {
            if (thist_n < THIST) {
                for (int i = 0; i < n; i++) thist[thist_n][i] = cmd[i];
                thist[thist_n][n] = 0; thist_n++;
            } else {
                for (int r = 0; r < THIST - 1; r++) for (int c = 0; c < 128; c++) thist[r][c] = thist[r + 1][c];
                for (int i = 0; i < n; i++) thist[THIST - 1][i] = cmd[i];
                thist[THIST - 1][n] = 0;
            }
        }
        thist_pos = thist_n;

        gcol = 0; next_line();
        console_set_putc_sink(term_putc_export);
        shell_dispatch(cmd);
        console_set_putc_sink(0);
        if (gcol != 0) next_line();
        print_prompt();
    } else if (k == KEY_UP) {
        if (thist_pos > 0) { thist_pos--; fill_line_from(thist[thist_pos]); }
    } else if (k == KEY_DOWN) {
        if (thist_pos < thist_n) {
            thist_pos++;
            fill_line_from(thist_pos < thist_n ? thist[thist_pos] : "");
        }
    } else if (k == '\b') {
        if (input_len > 0) {
            input_len--;
            input_line[input_len] = 0;
            fill_line_from(input_line);
        }
    } else if (k >= 32 && k < 127) {
        if (input_len < (int)sizeof(input_line) - 1) {
            input_line[input_len++] = (char)k;
            input_line[input_len] = 0;
            fill_line_from(input_line);
        }
    }
}

int termwin_open(void) {
    if (term_id >= 0 && wm_is_open_as(term_id, "Terminal")) { wm_focus(term_id); return term_id; }
    term_id = -1;
    set_theme(cur_theme);
    term_clear();
    term_puts("CaspianOS v1 Terminal\n", ansi_pal[14]);
    term_puts("try: help, ls, colors, theme 0-3, cpk-get\n\n", ansi_pal[11]);
    print_prompt();
    term_id = wm_open("Terminal", 22, 40, 756, 504, term_draw, term_key, term_click);
    wm_set_icon(term_id, UI_ICON_TERMINAL);
    return term_id;
}
int termwin_id(void) { return term_id; }
void termwin_scroll(int d) {
    if (term_id < 0 || !wm_is_open_as(term_id, "Terminal")) return;
    tscroll += d;
    clamp_tscroll();
}
