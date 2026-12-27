#pragma once
#include <stdint.h>
int setwin_open(void);
void settings_load(void);
int settings_save(void);
int settings_apply_custom(int style, int dark, int accent, int wall);
void setwin_toggle_theme(void);
extern int theme_dark;
extern int accent_idx;
extern int wall_idx;
extern int wall_mode;
extern int tz_offset;
extern int tz_minutes_offset;
extern uint32_t wall_top;
extern uint32_t wall_bot;
