#pragma once
#include <stdint.h>

/* CaspianOS desktop UI toolkit: theme, widgets, icons, wallpapers. */

typedef struct {
    int dark;
    uint32_t content;       /* app content background */
    uint32_t content2;      /* toolbar / statusbar / sidebar background */
    uint32_t surface;       /* cards, panels */
    uint32_t surface_lo;    /* lower half of card gradient */
    uint32_t surface2;      /* secondary buttons, hover */
    uint32_t surface3;      /* pressed / stronger hover */
    uint32_t well;          /* text fields, editor wells, displays */
    uint32_t border;        /* subtle borders */
    uint32_t border2;       /* stronger borders */
    uint32_t text;          /* primary text */
    uint32_t text_dim;      /* secondary text */
    uint32_t text_mute;     /* tertiary / hints */
    uint32_t accent;        /* active accent */
    uint32_t accent_hi;     /* lighter accent for hover/text */
    uint32_t accent_lo;     /* darker accent */
    uint32_t accent_soft;   /* accent mixed with content (~22%) */
    uint32_t accent_soft2;  /* accent mixed with content (~38%) */
    uint32_t on_accent;     /* text drawn on accent fills */
    uint32_t danger;
    uint32_t danger_hi;
    uint32_t danger_soft;
    uint32_t danger_text;
    uint32_t success;
    uint32_t success_soft;
    uint32_t success_text;
    uint32_t warn;
    uint32_t warn_soft;
    uint32_t title_top;     /* window titlebar gradient */
    uint32_t title_bot;
    uint32_t title_fg;
    uint32_t title_dim;
    uint32_t border_win;
    uint32_t menu;
    uint32_t menu_border;
} ui_theme_t;

const ui_theme_t *ui_theme(void);
uint32_t ui_mix(uint32_t a, uint32_t b, int t);     /* t = 0..255 */
int  ui_lum(uint32_t c);

/* pointer / hover tracking (set by the desktop and installer loops) */
void ui_set_mouse(int x, int y);
int  ui_mouse_x(void);
int  ui_mouse_y(void);
int  ui_hover(int x, int y, int w, int h);
void ui_draw_cursor(int mx, int my);
void ui_cursor_invalidate(void);
void ui_cursor_move(int mx, int my);
int  ui_cursor_saved(int *x, int *y);
void ui_cursor_restore(void);

/* text helpers (anti-aliased, blended onto whatever is below) */
int  ui_text_w(const char *s, int sc);
void ui_text(int x, int y, const char *s, uint32_t col, int sc);
void ui_text_c(int cx, int y, const char *s, uint32_t col, int sc);
void ui_text_r(int rx, int y, const char *s, uint32_t col, int sc);
void ui_text_fit(int x, int y, int maxw, const char *s, uint32_t col, int sc);
void ui_text_fit_c(int cx, int y, int maxw, const char *s, uint32_t col, int sc);
void ui_text_fit_r(int rx, int y, int maxw, const char *s, uint32_t col, int sc);
void ui_text_in(int x, int y, int w, int h, const char *s, uint32_t col, int sc);

/* widgets */
enum { UI_BTN_NORMAL = 0, UI_BTN_PRIMARY, UI_BTN_DANGER, UI_BTN_GHOST, UI_BTN_SOFT, UI_BTN_DISABLED };
void ui_button(int x, int y, int w, int h, const char *label, int style, int hover);
void ui_card(int x, int y, int w, int h, int r);
void ui_inset(int x, int y, int w, int h, int r, int focus);
void ui_tile(int x, int y, int w, int h, int r, int state);   /* 0 idle, 1 hover, 2 selected, 3 selected+hover */
void ui_separator(int x, int y, int w);
void ui_check(int cx, int cy, uint32_t col);
void ui_avatar(int cx, int cy, int r, const char *name, int state);   /* 0 idle, 1 hover, 2 selected */
void ui_format_size(uint32_t bytes, char *out);
int  ui_itoa(long long v, char *out);

/* icons */
enum {
    UI_ICON_TERMINAL = 0, UI_ICON_FILES, UI_ICON_SETTINGS, UI_ICON_CALC, UI_ICON_CLOCK,
    UI_ICON_NOTEPAD, UI_ICON_TRASH, UI_ICON_ABOUT, UI_ICON_INSTALL,
    UI_ICON_TASKS, UI_ICON_CALENDAR, UI_ICON_PAINT, UI_ICON_PHOTOS, UI_ICON_SNAKE, UI_ICON_PACKAGES,
    UI_ICON_DOC, UI_ICON_LOGO, UI_ICON_AVATAR, UI_ICON_POWER, UI_ICON_RESTART, UI_ICON_LOGOUT, UI_ICON_PANIC,
    UI_ICON_FOLDER, UI_ICON_CHESS, UI_ICON_LAUNCHPAD
};
void ui_icon(int icon, int x, int y, int size);
void ui_icon_c(int icon, int cx, int cy, int size);
void ui_logo(int cx, int cy, int r);

/* wallpapers */
#define UI_WALL_COUNT 10
#define UI_THUMB_W 90
#define UI_THUMB_H 46
void ui_wallpaper(uint32_t *dst, int w, int h, int stride_px, int mode, int idx, uint32_t top, uint32_t bottom);
const char *ui_wall_name(int idx);
const uint32_t *ui_wall_thumb(int idx);

/* clock / date helpers */
int  ui_sin(int t);            /* t in 0..1023 -> -256..256 */
int  ui_cos(int t);
void ui_time_str(char *out, int with_seconds);
void ui_timezone_str(char *out);
void ui_date_local(int *year, int *month, int *day);
void ui_date_short(char *out); /* "Sat, Dec 26" */
void ui_date_long(char *out);  /* "Saturday, 26 December 2026" */
