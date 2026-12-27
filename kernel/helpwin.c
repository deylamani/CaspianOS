#include "helpwin.h"
#include "ui.h"
#include "wm.h"
#include "console.h"
#include "keyboard.h"

#define HELP_ROW 25
#define HELP_VISIBLE 11

typedef struct { const char *command; const char *description; } help_entry_t;
static const help_entry_t help_entries[] = {
    { "Files", "ls [path], cat, write, append, cp, mv, rm, mkdir, rmdir, find" },
    { "Text", "nano FILE edits text; notes is a shell alias; Notepad is in Start" },
    { "Search", "grep TEXT FILE, head FILE [LINES], tail FILE [LINES], wc FILE" },
    { "System", "version, uname, cpu, mem, pci, drivers, uptime, top" },
    { "Disk", "disk list shows disk status; format yes erases and creates CaspianFS" },
    { "Packages", "cpk-get list [installed|available], search [TERM]" },
    { "Packages", "cpk-get install NAME, remove NAME, update [NAME|all]" },
    { "Apps", "Task List saves a small checklist to CaspianFS" },
    { "Apps", "Unit Converter handles length, mass, Celsius and Fahrenheit" },
    { "Apps", "CSV Viewer previews a CaspianFS text file without changing it" },
    { "Native apps", "C/C++ ABI examples and CAPP source bundles; no runtime loading" },
    { "Desktop", "Open apps from Start; drag title bars; double-click to maximize" },
    { "Settings", "Choose theme, accent, wallpaper, clock and account options" },
    { "Arguments", "Quote arguments with spaces: cat \"my notes.txt\"" },
    { "Safety", "Back up disk.img before disk or filesystem experiments" },
    { "Limits", "No userspace, process scheduler, or network stack is implemented" },
    { "More help", "Use help for the full shell command list; man COMMAND for details" },
};
#define HELP_COUNT ((int)(sizeof(help_entries) / sizeof(help_entries[0])))

static int help_id = -1;
static int help_top;

static void help_draw(int id, int x, int y, int w, int h) {
    (void)id; (void)h;
    const ui_theme_t *t = ui_theme();
    ui_text(x + 18, y + 16, "CaspianOS Help", t->accent_hi, 2);
    ui_text_fit_r(x + w - 18, y + 20, w - 220, "Up/Down or Page Up/Down to browse",
                  t->text_mute, 1);
    ui_separator(x + 16, y + 44, w - 32);
    for (int row = 0; row < HELP_VISIBLE; row++) {
        int index = help_top + row;
        if (index >= HELP_COUNT) break;
        int ry = y + 56 + row * HELP_ROW;
        if ((row & 1) == 0) console_round(x + 16, ry - 3, w - 32, HELP_ROW, 5, t->surface);
        ui_text(x + 28, ry + 4, help_entries[index].command, t->accent_hi, 1);
        ui_text_fit(x + 140, ry + 4, w - 170, help_entries[index].description,
                    t->text_dim, 1);
    }
    ui_text_fit(x + 18, y + h - 22, w - 36,
                "This guide describes the current built-in kernel shell and apps.",
                t->text_mute, 1);
}

static void help_key(int id, int key) {
    (void)id;
    int max_top = HELP_COUNT - HELP_VISIBLE;
    if (max_top < 0) max_top = 0;
    if (key == KEY_UP && help_top > 0) help_top--;
    else if (key == KEY_DOWN && help_top < max_top) help_top++;
    else if (key == KEY_PGUP) { help_top -= HELP_VISIBLE; if (help_top < 0) help_top = 0; }
    else if (key == KEY_PGDN) { help_top += HELP_VISIBLE; if (help_top > max_top) help_top = max_top; }
    else if (key == KEY_HOME) help_top = 0;
    else if (key == KEY_END) help_top = max_top;
}
static void help_click(int id, int x, int y) { (void)id; (void)x; (void)y; }

int helpwin_open(void) {
    if (help_id >= 0 && wm_is_open_as(help_id, "Help")) { wm_focus(help_id); return help_id; }
    help_id = wm_open("Help", 150, 80, 680, 420, help_draw, help_key, help_click);
    if (help_id >= 0) wm_set_icon(help_id, UI_ICON_DOC);
    help_top = 0;
    return help_id;
}

int helpwin_id(void) { return help_id; }

void helpwin_scroll(int delta) {
    if (help_id < 0 || !wm_is_open_as(help_id, "Help")) return;
    int max_top = HELP_COUNT - HELP_VISIBLE;
    if (max_top < 0) max_top = 0;
    help_top -= delta;
    if (help_top < 0) help_top = 0;
    if (help_top > max_top) help_top = max_top;
}
