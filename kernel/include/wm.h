#pragma once
#include <stdint.h>
#include "dock_layout.h"
#define WM_MAX 12
#define WM_TITLE_H 36
#define WM_TASKBAR_H 48
#define WM_MENUBAR_H 32

/* Desktop shell / window-manager styles. */
enum wm_style {
    WM_STYLE_CASPIAN = 0,
    WM_STYLE_MACOS = 1,
    WM_STYLE_WIN10 = 2,
    WM_STYLE_COUNT = 3
};
typedef void (*wm_draw_fn)(int id, int x, int y, int w, int h);
typedef void (*wm_key_fn)(int id, int key);
typedef void (*wm_click_fn)(int id, int lx, int ly);

int  wm_open(const char *title, int x, int y, int w, int h,
             wm_draw_fn draw, wm_key_fn key, wm_click_fn click);
void wm_close(int id);
void wm_close_all(void);
void wm_focus(int id);
int  wm_focused(void);
void wm_draw_all(void);
int  wm_draw_content(int id);
void wm_click(int mx, int my, int left);
void wm_key(int key);
void wm_set_theme(uint32_t bg, uint32_t panel, uint32_t fg, uint32_t accent);
void wm_get_theme(uint32_t *bg, uint32_t *panel, uint32_t *fg, uint32_t *accent);
int  wm_count(void);
const char *wm_title(int id);
int  wm_rect(int id, int *x, int *y, int *w, int *h);
void wm_drag_to(int mx, int my);
void wm_drag_end(void);
int wm_dragging(void);
int wm_is_open(int id);
void wm_minimize(int id);
void wm_restore(int id);
int  wm_is_minimized(int id);
int  wm_hit_test(int mx, int my);
int  wm_is_maximized(int id);
void wm_maximize(int id);
void wm_unmaximize(int id);
int wm_hit_id(int mx, int my);
void wm_set_icon(int id, int icon);
int  wm_icon(int id);
typedef void (*wm_motion_fn)(int mx, int my);
typedef int  (*wm_tick_fn)(void);
void wm_set_motion(wm_motion_fn fn);
void wm_set_tick(wm_tick_fn fn);
int  wm_tick(void);
void wm_set_dock_edge(int edge);
int  wm_dock_edge(void);
int  wm_effective_dock_edge(void);
void wm_set_style(int style);
int  wm_style(void);
int  wm_menubar_h(void);
int  wm_is_open_as(int id, const char *title);
uint32_t wm_generation(void);
int  wm_control_hover_key(int mx, int my);
void wm_work_area(int *x, int *y, int *w, int *h);
