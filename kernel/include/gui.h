#pragma once
#include <stdint.h>
void gui_main(void);
void gui_refresh_files(void);
void gui_notify(const char *message);
uint32_t gui_get_pinned_apps(void);
void gui_set_pinned_apps(uint32_t mask);
