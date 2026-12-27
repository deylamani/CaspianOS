#include <stdint.h>
#include <stddef.h>
#include "office.h"
#include "gui.h"
#include "ui.h"
#include "console.h"
#include "mouse.h"
#include "keyboard.h"
#include "users.h"
#include "kstring.h"
#include "installer.h"
#include "wm.h"
#include "termwin.h"
#include "fmwin.h"
#include "setwin.h"
#include "calcwin.h"
#include "clockwin.h"
#include "aboutwin.h"
#include "notepad.h"
#include "trashwin.h"
#include "taskman.h"
#include "calendar.h"
#include "paint.h"
#include "photos.h"
#include "snake.h"
#include "chess.h"
#include "packages.h"
#include "helpwin.h"
#include "storagewin.h"
#include "sysinfo.h"
#include "caspian_app.h"
#include "fs.h"
#include "io.h"
#include "pmm.h"
#include "pit.h"
#include "serial.h"
static int SW, SH;
static int mx, my, ml, mr;
static int state; /* 0 = login, 1 = desktop */
static char pin[32], login_err[48];
static int pcap, sel_user;
static int start_open;
static int menu_open = -1, control_open;
static int start_selected_app, start_selected_power, start_power_focus;
static int menu_selected = -1;
static int ctx_app = -1, ctx_window = -1;
static int blink_on;
static int ctx_open, ctx_type, ctx_x, ctx_y;
static char ctx_file[48];
static const char *ctx_items[6];
static int ctx_cnt;
#define GUI_BUILTIN_APP_COUNT 22
static uint32_t pinned_apps = (1u << 0) | (1u << 1) | (1u << 2) | (1u << 3) | (1u << 4);
static char notification_text[72];
static uint64_t notification_until;
static int notification_pending;
static int notification_shown;

/* Launchpad fullscreen app grid (used by macOS style). */
static int launchpad_open, lp_sel, lp_len, lp_count;
static char lp_query[20];
#define LP_MAX 32
static int lp_match[LP_MAX];

static int mb_h(void) { return wm_menubar_h(); }
static void launchpad_toggle(void);

static void scpy(char *d, const char *s, int n);
static int app_window(int app);
static int sm_app_count(void);
static uint32_t app_pin_mask(void);

void gui_notify(const char *message) {
    scpy(notification_text, message ? message : "", sizeof(notification_text));
    notification_until = pit_ticks() + 350;
    notification_pending = 1;
}

uint32_t gui_get_pinned_apps(void) { return pinned_apps; }

void gui_set_pinned_apps(uint32_t mask) {
    pinned_apps = mask & app_pin_mask();
}

/* ------------------------------------------------------------------ */
/* Small helpers                                                       */
/* ------------------------------------------------------------------ */

static int hit(int x, int y, int w, int h) { return mx >= x && mx < x + w && my >= y && my < y + h; }

static void scpy(char *d, const char *s, int n) {
    int i = 0;
    if (!s) { if (n > 0) d[0] = 0; return; }
    while (s[i] && i < n - 1) { d[i] = s[i]; i++; }
    if (n > 0) d[i] = 0;
}

static void gui_trace_hex16(int value) {
    static const char hex[] = "0123456789ABCDEF";
    char text[5] = {
        hex[(value >> 12) & 15], hex[(value >> 8) & 15],
        hex[(value >> 4) & 15], hex[value & 15], 0
    };
    serial_puts(text);
}

static int caret_blink(void) { return (int)((pit_ticks() / 50) & 1); }

static void append_str(char *dst, int *p, int max, const char *s) {
    while (*s && *p < max - 1) dst[(*p)++] = *s++;
    dst[*p] = 0;
}

/* ------------------------------------------------------------------ */
/* Wallpaper cache                                                     */
/* ------------------------------------------------------------------ */

struct wall_sig { int w, h, mode, idx; uint32_t top, bot; };
static uint32_t *wall_cache;
static struct wall_sig wall_sig;
static int wall_valid;

static void wall_cache_init(void) {
    size_t bytes = (size_t)SW * (size_t)SH * 4u;
    size_t pages = (bytes + PAGE_SIZE - 1) / PAGE_SIZE;
    uint64_t phys = pmm_alloc_pages(pages);
    wall_cache = phys ? (uint32_t *)phys_to_virt(phys) : 0;
    wall_valid = 0;
}

static int ensure_wallpaper(void) {
    if (!wall_cache) return 0;
    if (wall_valid && wall_sig.w == SW && wall_sig.h == SH && wall_sig.mode == wall_mode &&
        wall_sig.idx == wall_idx && wall_sig.top == wall_top && wall_sig.bot == wall_bot) return 1;
    ui_wallpaper(wall_cache, SW, SH, SW, wall_mode, wall_idx, wall_top, wall_bot);
    wall_sig.w = SW; wall_sig.h = SH; wall_sig.mode = wall_mode; wall_sig.idx = wall_idx;
    wall_sig.top = wall_top; wall_sig.bot = wall_bot;
    wall_valid = 1;
    return 1;
}

static void draw_wallpaper_now(void) {
    console_reset_clip();
    if (ensure_wallpaper()) console_blit_full(wall_cache, SW);
    else ui_wallpaper(console_draw_surface(), SW, SH, console_stride(), wall_mode, wall_idx, wall_top, wall_bot);
}

/* ------------------------------------------------------------------ */
/* Power actions                                                       */
/* ------------------------------------------------------------------ */

static void do_reboot(void) {
    extern int ata_flush(void); ata_flush();
    outb(0x64, 0xFE);
    struct { uint16_t l; uint64_t b; } __attribute__((packed)) z = { 0, 0 };
    __asm__ volatile("lidt %0; int3" : : "m"(z));
    for (;;) __asm__ volatile("hlt");
}
static void do_shutdown(void) {
    extern int ata_flush(void); ata_flush();
    outw(0x604, 0x2000); outw(0xB004, 0x2000); outw(0x4004, 0x3400);
    __asm__ volatile("cli");
    for (;;) __asm__ volatile("hlt");
}
static void do_panic(void) {
    console_reset_clip();
    console_rect(0, 0, SW, SH, 0x2E0710);
    console_rect_alpha(0, 0, SW, SH, 0x000000, 70);
    int cy = SH / 2;
    ui_icon_c(UI_ICON_PANIC, SW / 2, cy - 150, 60);
    ui_text_c(SW / 2 + 2, cy - 92 + 2, "KERNEL PANIC", 0x000000, 5);
    ui_text_c(SW / 2, cy - 92, "KERNEL PANIC", 0xFFFFFF, 5);
    ui_text_c(SW / 2, cy - 12, "panic ud - triggered from Start menu", 0xFFD4D4, 2);
    ui_text_c(SW / 2, cy + 30, "The system has been halted.", 0xFFB8B8, 2);
    ui_text_c(SW / 2, cy + 64, "Reboot or power off to continue.", 0xFF9B9B, 1);
    console_present_all();
    __asm__ volatile("ud2");
    for (;;) __asm__ volatile("hlt");
}
static void do_logout(void) {
    state = 0; pin[0] = 0; pcap = 0; login_err[0] = 0; sel_user = 0;
    start_open = 0; ctx_open = 0;
    wm_close_all();
}

/* ------------------------------------------------------------------ */
/* Desktop files                                                       */
/* ------------------------------------------------------------------ */

#define DF_MAX 16
static char df_names[DF_MAX][48];
static int df_cnt;

static int name_is_ppm(const char *n) {
    int l = 0; while (n[l]) l++;
    if (l < 5) return 0;
    const char *e = n + l - 4;
    return e[0] == '.' && (e[1] == 'p' || e[1] == 'P') &&
           (e[2] == 'p' || e[2] == 'P') && (e[3] == 'm' || e[3] == 'M');
}

static void scan_desktop_files(void) {
    df_cnt = 0;
    const char *n; uint32_t sz;
    for (int i = 0; fs_nth(i, &n, &sz) == 0 && df_cnt < DF_MAX; i++) {
        if (!n || !n[0] || n[0] == '.') continue;
        int has_slash = 0, len = 0;
        while (n[len]) { if (n[len] == '/') has_slash = 1; len++; }
        if (has_slash) continue;
        if (len >= 5 && !strcmp(n + len - 5, ".keep")) continue;
        int q = 0; while (n[q] && q < 47) { df_names[df_cnt][q] = n[q]; q++; }
        df_names[df_cnt][q] = 0;
        df_cnt++;
    }
    for (int i = 0; i < df_cnt; i++) for (int j = i + 1; j < df_cnt; j++) {
        if (strcmp(df_names[i], df_names[j]) > 0) {
            char tn[48];
            for (int q = 0; q < 48; q++) tn[q] = df_names[i][q];
            for (int q = 0; q < 48; q++) df_names[i][q] = df_names[j][q];
            for (int q = 0; q < 48; q++) df_names[j][q] = tn[q];
        }
    }
}

void gui_refresh_files(void) { scan_desktop_files(); }

static void desk_file_rect(int i, int *x, int *y) {
    int col = i & 3, row = i >> 2;
    int ax, ay;
    wm_work_area(&ax, &ay, 0, 0);
    *x = ax + 20 + col * 112;
    *y = ay + 20 + row * 96;
}

static void draw_desktop_files(void) {
    const ui_theme_t *t = ui_theme();
    for (int i = 0; i < df_cnt; i++) {
        int x, y; desk_file_rect(i, &x, &y);
        int hov = ui_hover(x, y, 100, 82);
        if (hov) {
            console_round_alpha(x, y, 100, 82, 12, t->dark ? 0xFFFFFF : 0xFFFFFF, t->dark ? 26 : 110);
            console_round_border(x, y, 100, 82, 12, 1, 0xFFFFFF, t->dark ? 46 : 200);
        }
        ui_icon(UI_ICON_DOC, x + 26, y + 8, 48);
        int cx = x + 50, ly = y + 64;
        if (hov) {
            ui_text_fit_c(cx + 1, ly + 1, 92, df_names[i], 0x000000, 1);
            ui_text_fit_c(cx, ly, 92, df_names[i], 0xFFFFFF, 1);
        } else {
            ui_text_fit_c(cx + 1, ly + 1, 92, df_names[i], 0x000000, 1);
            ui_text_fit_c(cx, ly, 92, df_names[i], 0xFFFFFF, 1);
        }
    }
}

/* ------------------------------------------------------------------ */
/* Context menu                                                        */
/* ------------------------------------------------------------------ */

#define CTX_W 236
#define CTX_PAD 6
#define CTX_ROW 32

static int ctx_h(void) { return ctx_cnt * CTX_ROW + CTX_PAD * 2; }

static void ctx_place(void) {
    int ax, ay, aw, ah;
    wm_work_area(&ax, &ay, &aw, &ah);
    int width = CTX_W < aw - 12 ? CTX_W : aw - 12;
    if (ctx_x + width > ax + aw - 6) ctx_x = ax + aw - 6 - width;
    if (ctx_y + ctx_h() > ay + ah - 6) ctx_y = ay + ah - 6 - ctx_h();
    if (ctx_x < ax + 6) ctx_x = ax + 6;
    if (ctx_y < ay + 6) ctx_y = ay + 6;
}

static void open_context_desktop(void) {
    ctx_open = 1; ctx_type = 0;
    ctx_x = mx; ctx_y = my;
    ctx_cnt = 5;
    ctx_items[0] = "New file";
    ctx_items[1] = "Recycle Bin";
    ctx_items[2] = "Settings";
    ctx_items[3] = "About";
    ctx_items[4] = "Refresh";
    ctx_place();
}
static void open_context_file(const char *name) {
    ctx_open = 1; ctx_type = 1;
    ctx_x = mx; ctx_y = my;
    scpy(ctx_file, name, 48);
    ctx_cnt = 2;
    ctx_items[0] = "Open";
    ctx_items[1] = "Move to Trash";
    ctx_place();
}

static void open_context_app(int app) {
    ctx_open = 1; ctx_type = 2; ctx_app = app;
    ctx_window = app_window(app);
    ctx_x = mx; ctx_y = my;
    ctx_cnt = ctx_window >= 0 ? 3 : 2;
    ctx_items[0] = ctx_window < 0 ? "Open application" :
                    (wm_is_minimized(ctx_window) ? "Restore window" :
                     (ctx_window == wm_focused() ? "Minimize window" : "Focus window"));
    ctx_items[1] = (pinned_apps & (1u << app)) ? "Unpin" : "Pin to Start and taskbar";
    if (ctx_window >= 0) ctx_items[2] = "Close window";
    ctx_place();
}

static void draw_context_menu(void) {
    if (!ctx_open) return;
    const ui_theme_t *t = ui_theme();
    int mw = CTX_W, mh = ctx_h();
    console_reset_clip();
    console_shadow(ctx_x, ctx_y, mw, mh, 12, 6, 14, t->dark ? 125 : 65);
    console_round(ctx_x, ctx_y, mw, mh, 12, t->menu);
    console_round_border(ctx_x, ctx_y, mw, mh, 12, 1, t->menu_border, 255);
    console_rect_alpha(ctx_x + 12, ctx_y + 1, mw - 24, 1, 0xFFFFFF, t->dark ? 26 : 120);
    for (int i = 0; i < ctx_cnt; i++) {
        int iy = ctx_y + CTX_PAD + i * CTX_ROW;
        int hov = ui_hover(ctx_x + 4, iy, mw - 8, CTX_ROW - 2);
        int danger = (ctx_type == 1 && i == 1) ||
                     (ctx_type == 2 && i == ctx_cnt - 1 && ctx_window >= 0);
        if (hov) console_round(ctx_x + 4, iy, mw - 8, CTX_ROW - 2, 8, danger ? t->danger_soft : t->accent_soft);
        uint32_t fg = danger ? t->danger_text : (hov ? t->text : t->text_dim);
        if (danger && !hov) fg = t->danger_text;
        ui_text(ctx_x + 16, iy + 8, ctx_items[i], fg, 2);
    }
}

/* ------------------------------------------------------------------ */
/* Start menu                                                          */
/* ------------------------------------------------------------------ */

#define SM_W 380
#define SM_PIN_APP_LIMIT 32

struct sm_layout {
    int x, y, w, h;
    int tile_w, tile_h, tile_y;
    int power_y, power_w, power_h;
};

static uint64_t start_anim_at;

static int start_all;   /* 0 = pinned apps, 1 = all apps */

static int sm_app_count(void);

/* App index shown in tile `slot`, or -1 if that slot is empty. */
static int sm_visible_app(int slot) {
    for (int i = 0, n = 0; i < sm_app_count(); i++) {
        if (!start_all && !(pinned_apps & (1u << i))) continue;
        if (n++ == slot) return i;
    }
    return -1;
}

static int sm_visible_count(void) {
    int n = 0;
    while (sm_visible_app(n) >= 0) n++;
    return n;
}

/* The "All apps" / "Back" button, without the slide-in offset. */
static void sm_toggle_rect(const struct sm_layout *l, int *x, int *y, int *w, int *h) {
    *w = 88; *h = 18;
    *x = l->x + l->w - *w - 14;
    *y = l->y + 71;
}

static void sm_toggle_view(void) {
    start_all = !start_all;
    start_selected_app = 0;
    start_power_focus = 0;
}

static void sm_layout_get(struct sm_layout *l) {
    l->w = SM_W;
    int ax, ay, aw, ah;
    wm_work_area(&ax, &ay, &aw, &ah);
    if (l->w > aw - 20) l->w = aw - 20;
    if (l->w < 1) l->w = aw;
    l->h = 640;
    int max_h = ah - 16;
    if (max_h < 1) max_h = ah;
    if (l->h > max_h) l->h = max_h;
    l->x = ax + 10;
    if (wm_effective_dock_edge() == DOCK_EDGE_RIGHT) l->x = ax + aw - l->w - 10;
    if (l->x + l->w > ax + aw - 10) l->x = ax + aw - l->w;
    if (l->x < ax) l->x = ax;
    l->y = ay + ah - 8 - l->h;
    if (l->y < ay + 4) l->y = ay + 4;

    l->tile_w = (l->w - 28 - 16) / 3;
    l->tile_y = 90;
    l->power_h = l->h < 500 ? 26 : 28;
    l->power_y = l->h - (16 + l->power_h * 2 + 4 + 18);
    l->power_w = (l->w - 28 - 8) / 2;
    int grid_h = l->power_y - 10 - l->tile_y - 10;
    int rows = (sm_visible_count() + 2) / 3;
    if (rows < 1) rows = 1;
    l->tile_h = (grid_h - (rows - 1) * 4) / rows;
    if (l->tile_h > 68) l->tile_h = 68;
    if (l->tile_h < 32) l->tile_h = 32;
}

static void sm_tile_rect(const struct sm_layout *l, int i, int *x, int *y) {
    int col = i % 3, row = i / 3;
    *x = l->x + 14 + col * (l->tile_w + 8);
    *y = l->y + l->tile_y + row * (l->tile_h + 4);
}

static void sm_power_rect(const struct sm_layout *l, int i, int *x, int *y) {
    int col = i % 2, row = i / 2;
    *x = l->x + 14 + col * (l->power_w + 8);
    *y = l->y + l->power_y + 16 + row * (l->power_h + 4);
}

static int sm_y(void) {
    struct sm_layout l;
    sm_layout_get(&l);
    if (start_open) {
        uint64_t elapsed = pit_ticks() - start_anim_at;
        if (elapsed < 12) {
            int remaining = (int)(12 - elapsed);
            return l.y + remaining * remaining * 18 / 144;
        }
    }
    return l.y;
}

static const char *const builtin_sm_apps[GUI_BUILTIN_APP_COUNT] = {
    "Terminal", "Files", "Settings", "Calculator", "Clock",
    "Notepad", "Tasks", "Calendar", "Paint", "Photos",
    "Snake", "Packages", "Recycle Bin", "About", "Install",
    "Help", "Storage", "System Info", "Chess",
    "Writer", "Sheets", "Slides"
};
static const char *const builtin_window_titles[GUI_BUILTIN_APP_COUNT] = {
    "Terminal", "Files", "Settings", "Calculator", "Clock",
    "Notepad", "System Monitor", "Calendar", "Paint", "Photos",
    "Snake", "Package Center", "Recycle Bin", "About CaspianOS", "Installer",
    "Help", "Storage", "System Information", "Chess",
    "Writer", "Sheets", "Slides"
};
static const int builtin_sm_icons[GUI_BUILTIN_APP_COUNT] = {
    UI_ICON_TERMINAL, UI_ICON_FILES, UI_ICON_SETTINGS, UI_ICON_CALC, UI_ICON_CLOCK,
    UI_ICON_NOTEPAD, UI_ICON_TASKS, UI_ICON_CALENDAR, UI_ICON_PAINT, UI_ICON_PHOTOS,
    UI_ICON_SNAKE, UI_ICON_PACKAGES, UI_ICON_TRASH, UI_ICON_ABOUT, UI_ICON_INSTALL,
    UI_ICON_ABOUT, UI_ICON_FILES, UI_ICON_TASKS, UI_ICON_CHESS,
    UI_ICON_NOTEPAD, UI_ICON_CALC, UI_ICON_PHOTOS
};
static const char *const sm_power[4] = { "Log out", "Restart", "Shut down", "Kernel panic" };
static const int sm_power_icons[4] = { UI_ICON_LOGOUT, UI_ICON_RESTART, UI_ICON_POWER, UI_ICON_PANIC };

static int sm_app_count(void) {
    uint32_t count = caspian_app_count();
    uint32_t max_custom = SM_PIN_APP_LIMIT - GUI_BUILTIN_APP_COUNT;
    if (count > max_custom) count = max_custom;
    return GUI_BUILTIN_APP_COUNT + (int)count;
}

static uint32_t app_pin_mask(void) {
    int count = sm_app_count();
    return count >= 32 ? UINT32_MAX : ((1u << count) - 1u);
}

static const char *sm_app_name(int index) {
    if (index >= 0 && index < GUI_BUILTIN_APP_COUNT) return builtin_sm_apps[index];
    const caspian_app_v1_t *app = caspian_app_at((uint32_t)(index - GUI_BUILTIN_APP_COUNT));
    return app ? app->title : "";
}

static const char *sm_app_window_title(int index) {
    if (index >= 0 && index < GUI_BUILTIN_APP_COUNT)
        return builtin_window_titles[index];
    const caspian_app_v1_t *app = caspian_app_at((uint32_t)(index - GUI_BUILTIN_APP_COUNT));
    return app ? app->title : "";
}

static int sm_app_icon(int index) {
    if (index >= 0 && index < GUI_BUILTIN_APP_COUNT) return builtin_sm_icons[index];
    return UI_ICON_DOC;
}

static void launch_app(int idx) {
    switch (idx) {
    case 0: termwin_open(); break;
    case 1: fmwin_open(); break;
    case 2: setwin_open(); break;
    case 3: calcwin_open(); break;
    case 4: clockwin_open(); break;
    case 5: notepad_open(); break;
    case 6: taskman_open(); break;
    case 7: calendar_open(); break;
    case 8: paintwin_open(); break;
    case 9: photos_open(); break;
    case 10: snake_open(); break;
    case 11: packages_open(); break;
    case 12: trashwin_open(); break;
    case 13: aboutwin_open(); break;
    case 14: installer_run(); users_init(); settings_load(); scan_desktop_files(); wall_valid = 0; break;
    case 15: helpwin_open(); break;
    case 16: storagewin_open(); break;
    case 17: sysinfo_open(); break;
    case 18: chess_open(); break;
    case 19: case 20: case 21: office_open(idx - 19); break;
    default:
        if (idx >= GUI_BUILTIN_APP_COUNT) {
            int native_id = caspian_app_launch((uint32_t)(idx - GUI_BUILTIN_APP_COUNT));
            if (native_id < 0) gui_notify("Unable to open native app");
            else wm_set_icon(native_id, UI_ICON_DOC);
        }
        break;
    }
}

static void draw_start_menu(void) {
    const ui_theme_t *t = ui_theme();
    int w10 = wm_style() == WM_STYLE_WIN10;
    struct sm_layout l;
    sm_layout_get(&l);
    int sx = l.x, sy = sm_y(), mw = l.w, mh = l.h;
    int rr = w10 ? 3 : 16;
    uint32_t mbg = w10 ? 0x1C1C22 : t->menu;
    uint32_t mbg2 = w10 ? 0x16161B : (t->dark ? 0x0A1322 : 0xF1F5FB);
    uint32_t mbd = w10 ? 0x3A3A44 : t->menu_border;
    uint32_t txt = w10 ? 0xF5F5F8 : t->text;
    uint32_t tdim = w10 ? 0xB9BAC6 : t->text_dim;
    uint32_t tmute = w10 ? 0x808392 : t->text_mute;
    uint32_t surf = w10 ? 0x2E2E38 : t->surface2;
    console_reset_clip();
    console_shadow(sx, sy, mw, mh, rr, 8, 22, w10 ? 160 : (t->dark ? 130 : 75));
    console_round_grad(sx, sy, mw, mh, rr, mbg, mbg2);
    console_round_border(sx, sy, mw, mh, rr, 1, mbd, 255);
    console_rect_alpha(sx + (w10 ? 0 : 16), sy + 1, mw - (w10 ? 0 : 32), 1, 0xFFFFFF, w10 ? 26 : (t->dark ? 28 : 170));

    /* header */
    ui_avatar(sx + 36, sy + 34, 20, user_name(), 2);
    ui_text(sx + 68, sy + 18, user_name(), txt, 2);
    ui_text(sx + 68, sy + 42, "CaspianOS v1", tdim, 1);
    ui_separator(sx + 16, sy + 68, mw - 32);

    /* applications */
    ui_text(sx + 20, sy + 76, start_all ? "ALL APPS" : "PINNED", tmute, 1);
    {
        int bx, by, bw, bh;
        sm_toggle_rect(&l, &bx, &by, &bw, &bh);
        by += sy - l.y;
        console_round(bx, by, bw, bh, w10 ? 2 : 9,
                      ui_hover(bx, by, bw, bh) ? ui_mix(surf, t->accent, 90) : surf);
        ui_text_c(bx + bw / 2, by + 5, start_all ? "< Back" : "All apps >", txt, 1);
    }
    if (!sm_visible_count())
        ui_text(sx + 20, sy + l.tile_y + 12, "Nothing pinned. Open All apps.", tdim, 1);
    for (int i = 0; i < sm_visible_count(); i++) {
        int app = sm_visible_app(i);
        int tx, ty;
        sm_tile_rect(&l, i, &tx, &ty);
        ty += sy - l.y;
        int hov = ui_hover(tx, ty, l.tile_w, l.tile_h);
        int selected = !start_power_focus && i == start_selected_app;
        if (w10) {
            uint32_t fill = selected ? ui_mix(0x252630, t->accent, 120) : (hov ? surf : 0);
            if (hov && !selected) fill = ui_mix(0x1C1C22, 0xFFFFFF, 16);
            if (fill) console_round(tx, ty, l.tile_w, l.tile_h, 3, fill);
            if (selected) console_round_border(tx, ty, l.tile_w, l.tile_h, 3, 2, t->accent, 235);
        } else {
            ui_tile(tx, ty, l.tile_w, l.tile_h, 10, (hov || selected) ? 1 : 0);
            if (selected)
                console_round_border(tx, ty, l.tile_w, l.tile_h, 10, 2, t->accent, 230);
        }
        int icon_size = l.tile_h >= 54 ? 30 : 18;
        int icon_y = ty + (l.tile_h >= 54 ? 5 : 3);
        ui_icon_c(sm_app_icon(app), tx + l.tile_w / 2, icon_y + icon_size / 2, icon_size);
        ui_text_fit_c(tx + l.tile_w / 2, ty + l.tile_h - 12, l.tile_w - 8,
                      sm_app_name(app), hov ? txt : tdim, 1);
    }

    ui_separator(sx + 16, sy + l.power_y - 10, mw - 32);
    ui_text(sx + 20, sy + l.power_y, "POWER", tmute, 1);
    for (int i = 0; i < 4; i++) {
        int px, py;
        sm_power_rect(&l, i, &px, &py);
        int hov = ui_hover(px, py, l.power_w, l.power_h);
        int selected = start_power_focus && i == start_selected_power;
        int danger = (i == 3);
        int pr = w10 ? 2 : 8;
        uint32_t fill = danger ? ((hov || selected) ? (w10 ? 0x5A1F24 : t->danger_soft) : 0) :
                                 ((hov || selected) ? surf : 0);
        if (fill) console_round(px, py, l.power_w, l.power_h, pr, fill);
        if (selected) console_round_border(px, py, l.power_w, l.power_h, pr, 2,
                                            danger ? (w10 ? 0xFF6B6B : t->danger) : t->accent, 230);
        else if (danger && hov) console_round_border(px, py, l.power_w, l.power_h, pr, 1, t->danger, 120);
        int icon_size = l.power_h < 28 ? 18 : 20;
        ui_icon(sm_power_icons[i], px + 8, py + (l.power_h - icon_size) / 2, icon_size);
        uint32_t fg = danger ? (w10 ? 0xFF9DA2 : t->danger_text) : (hov ? txt : tdim);
        ui_text_fit(px + 34, py + (l.power_h - 8) / 2, l.power_w - 38, sm_power[i], fg, 1);
    }
}

/* ------------------------------------------------------------------ */
/* Launchpad (macOS style app launcher overlay)                        */
/* ------------------------------------------------------------------ */

struct lp_layout {
    int cols, rows, cell_w, cell_h, icon, x0, y0;
};

static void lp_layout_get(struct lp_layout *L) {
    int n = lp_count > 0 ? lp_count : 1;
    int cols = SW >= 960 ? 6 : (SW >= 760 ? 5 : 4);
    int rows = (n + cols - 1) / cols;
    int avail_h = SH - 152 - 66;
    if (avail_h < 100) avail_h = 100;
    int cell_h = avail_h / (rows > 0 ? rows : 1);
    if (cell_h > 138) cell_h = 138;
    if (cell_h < 78) cell_h = 78;
    int cell_w = (SW - 96) / cols;
    if (cell_w > 172) cell_w = 172;
    if (cell_w < 64) cell_w = 64;
    L->cols = cols; L->rows = rows; L->cell_w = cell_w; L->cell_h = cell_h;
    L->x0 = (SW - cols * cell_w) / 2;
    int total_h = rows * cell_h;
    int area_y = 148, area_b = SH - 58;
    if (area_b - area_y > total_h) L->y0 = area_y + (area_b - area_y - total_h) / 2;
    else L->y0 = area_y;
    int isz = cell_h - 56;
    if (isz > 64) isz = 64;
    if (isz < 32) isz = 32;
    L->icon = isz;
}

static void lp_search_rect(int *x, int *y, int *w, int *h) {
    int fw = SW - 120; if (fw > 420) fw = 420; if (fw < 120) fw = SW > 20 ? SW - 20 : 20;
    *x = (SW - fw) / 2; *y = 78; *w = fw; *h = 32;
}

static int lp_cell_at(int x, int y) {
    if (lp_count <= 0) return -1;
    struct lp_layout L; lp_layout_get(&L);
    for (int m = 0; m < lp_count; m++) {
        int col = m % L.cols, row = m / L.cols;
        int cx0 = L.x0 + col * L.cell_w, cy0 = L.y0 + row * L.cell_h;
        if (x >= cx0 && x < cx0 + L.cell_w && y >= cy0 && y < cy0 + L.cell_h) return m;
    }
    return -1;
}

static void lp_rebuild(void) {
    lp_count = 0;
    for (int i = 0; i < sm_app_count() && lp_count < LP_MAX; i++) {
        const char *name = sm_app_name(i);
        int match = lp_len == 0;
        if (!match) {
            for (int off = 0; name[off]; off++) {
                int k = 0;
                while (k < lp_len && name[off + k]) {
                    int a = name[off + k], b = lp_query[k];
                    if (a >= 'A' && a <= 'Z') a += 32;
                    if (b >= 'A' && b <= 'Z') b += 32;
                    if (a != b) break;
                    k++;
                }
                if (k == lp_len) { match = 1; break; }
            }
        }
        if (match) lp_match[lp_count++] = i;
    }
    if (lp_sel >= lp_count) lp_sel = lp_count > 0 ? lp_count - 1 : 0;
    if (lp_sel < 0) lp_sel = 0;
}

static void launchpad_toggle(void) {
    launchpad_open = !launchpad_open;
    start_open = 0; ctx_open = 0; control_open = 0;
    menu_open = -1; menu_selected = -1;
    if (launchpad_open) {
        lp_len = 0; lp_query[0] = 0; lp_sel = 0;
        lp_rebuild();
    }
}

static void draw_launchpad(void) {
    ensure_wallpaper();
    console_reset_clip();
    console_blit_full(wall_cache, SW);
    console_rect_alpha(0, 0, SW, SH, 0x060A14, 156);
    console_rect_alpha(0, 0, SW, 118, 0x000000, 48);

    ui_text_c(SW / 2, 26, "Launchpad", 0xF5F8FF, 3);
    int fx, fy, fw, fh;
    lp_search_rect(&fx, &fy, &fw, &fh);
    console_round_alpha(fx, fy, fw, fh, 10, 0x0A1322, 160);
    console_round_border(fx, fy, fw, fh, 10, 1, 0xBFD4F5, 115);
    if (lp_len) ui_text(fx + 14, fy + 11, lp_query, 0xF4F7FF, 1);
    else ui_text(fx + 14, fy + 11, "Search apps", 0x9FB0C8, 1);
    if (blink_on) {
        int tw = ui_text_w(lp_len ? lp_query : "Search apps", 1);
        console_rect(fx + 15 + tw, fy + 10, 1, 12, 0xDCE9FF);
    }

    struct lp_layout L; lp_layout_get(&L);
    if (lp_count == 0) {
        ui_text_c(SW / 2, 260, "No apps match your search", 0xC8D5EA, 2);
    }
    for (int m = 0; m < lp_count; m++) {
        int app = lp_match[m];
        int col = m % L.cols, row = m / L.cols;
        int cx0 = L.x0 + col * L.cell_w, cy0 = L.y0 + row * L.cell_h;
        int hov = ui_hover(cx0, cy0, L.cell_w, L.cell_h);
        if (hov && lp_sel != m) lp_sel = m;
        int sel = (m == lp_sel) || hov;
        if (sel) {
            console_round_alpha(cx0 + 8, cy0 + 4, L.cell_w - 16, L.cell_h - 8, 16,
                                0xFFFFFF, hov ? 42 : 24);
            console_round_border(cx0 + 8, cy0 + 4, L.cell_w - 16, L.cell_h - 8, 16, 1,
                                 m == lp_sel ? 0xDCE8FF : 0xFFFFFF, hov ? 120 : 60);
        }
        int isz = L.icon;
        int icon_y = cy0 + (L.cell_h - 24 - isz) / 2;
        ui_icon_c(sm_app_icon(app), cx0 + L.cell_w / 2, icon_y + isz / 2, isz);
        ui_text_fit_c(cx0 + L.cell_w / 2, cy0 + L.cell_h - 21, L.cell_w - 10,
                      sm_app_name(app), hov ? 0xFFFFFF : 0xE4ECFA, 1);
    }

    char foot[72]; int fp = 0; foot[0] = 0;
    append_str(foot, &fp, 72, "Click an app to open  |  Type to filter  |  Arrow keys + Enter  |  Esc to close");
    ui_text_fit_c(SW / 2, SH - 26, SW - 24, foot, 0xB8C7DF, 1);
}

static void launchpad_click(void) {
    int fx, fy, fw, fh;
    lp_search_rect(&fx, &fy, &fw, &fh);
    if (hit(fx, fy, fw, fh)) return;
    int m = lp_cell_at(mx, my);
    if (m >= 0 && m < lp_count) {
        int app = lp_match[m];
        launchpad_open = 0;
        launch_app(app);
    } else {
        launchpad_open = 0;
    }
}

static int launchpad_key(int k) {
    if (!launchpad_open) return 0;
    if (k == 27 || k == KEY_START) { launchpad_open = 0; return 1; }
    if (k == KEY_ALT_TAB) { launchpad_open = 0; return 0; }
    if (k == KEY_LEFT || k == KEY_RIGHT || k == KEY_UP || k == KEY_DOWN) {
        if (lp_count <= 0) return 1;
        struct lp_layout L; lp_layout_get(&L);
        int col = lp_sel % L.cols, row = lp_sel / L.cols;
        int rows = (lp_count + L.cols - 1) / L.cols;
        if (k == KEY_LEFT) { if (col > 0) lp_sel--; }
        else if (k == KEY_RIGHT) { if (lp_sel + 1 < lp_count) lp_sel++; }
        else if (k == KEY_UP) { if (row > 0) lp_sel -= L.cols; }
        else if (k == KEY_DOWN) { if (row + 1 < rows && lp_sel + L.cols < lp_count) lp_sel += L.cols; }
        return 1;
    }
    if (k == '\n') {
        if (lp_count > 0 && lp_sel >= 0 && lp_sel < lp_count) {
            int app = lp_match[lp_sel];
            launchpad_open = 0;
            launch_app(app);
        }
        return 1;
    }
    if (k == '\b') {
        if (lp_len > 0) { lp_query[--lp_len] = 0; lp_sel = 0; lp_rebuild(); }
        return 1;
    }
    if (k >= 32 && k < 127) {
        if (lp_len < 18) {
            lp_query[lp_len++] = (char)k;
            lp_query[lp_len] = 0;
            lp_sel = 0;
            lp_rebuild();
        }
        return 1;
    }
    return 1;
}

/* ------------------------------------------------------------------ */
/* Login screen                                                        */
/* ------------------------------------------------------------------ */

#define LG_W 460
#define LG_H 276
static int lg_x(void) { return (SW - LG_W) / 2; }
static int lg_y(void) { return SH >= 560 ? 186 : (SH - LG_H) / 2; }

static void login_avatar_layout(int *n, int *sp, int *r, int *ax0, int *cy) {
    int nu = user_count();
    if (nu > 4) nu = 4;
    if (nu < 0) nu = 0;
    *n = nu;
    *sp = 96;
    *r = 24;
    *ax0 = SW / 2 - (nu > 1 ? ((nu - 1) * (*sp)) / 2 : 0);
    *cy = lg_y() + 92;
}

static void attempt_login(void) {
    login_err[0] = 0;
    int nu = user_count();
    if (sel_user < 0 || sel_user >= nu) { scpy(login_err, "Select an account", 48); return; }
    user_set_current(user_name_at(sel_user));
    if (user_has_password() && !user_check_pw(pin)) {
        scpy(login_err, "Incorrect password", 48);
        pcap = 0; pin[0] = 0;
        return;
    }
    state = 1; pcap = 0; pin[0] = 0; login_err[0] = 0;
    start_open = 0; ctx_open = 0;
    settings_load();
    scan_desktop_files();
    wm_close_all();
}

static void draw_login(void) {
    const ui_theme_t *t = ui_theme();
    ui_cursor_invalidate();
    console_reset_clip();
    draw_wallpaper_now();
    console_rect_alpha(0, 0, SW, SH, 0x050D1A, 108);
    console_rect_alpha(0, 0, SW, 140, 0x030812, 70);

    /* big clock + date */
    char ts[16]; ui_time_str(ts, 0);
    int cy0 = 30;
    ui_text_c(SW / 2 + 2, cy0 + 2, ts, 0x050A14, 7);
    ui_text_c(SW / 2, cy0, ts, 0xF6FAFF, 7);
    console_round(SW / 2 - 18, 94, 36, 2, 1, ui_mix(t->accent, 0xFFFFFF, 60));
    char ds[48]; ui_date_long(ds);
    ui_text_c(SW / 2, 104, ds, 0xD5E4F8, 2);

    /* glass sign-in card */
    int lx = lg_x(), ly = lg_y();
    console_shadow(lx, ly, LG_W, LG_H, 18, 10, 24, 140);
    console_round_grad_alpha(lx, ly, LG_W, LG_H, 18, 0x172A47, 0x0A1528, 210);
    console_round_border(lx, ly, LG_W, LG_H, 18, 1, 0x9CC3FF, 76);
    console_rect_alpha(lx + 22, ly + 1, LG_W - 44, 1, 0xFFFFFF, 46);

    ui_text_c(SW / 2, ly + 16, "Welcome to CaspianOS", 0xF6FAFF, 2);
    ui_text_c(SW / 2, ly + 39, "Choose an account, then enter your password", 0xA9C0DE, 1);

    int n, sp, ar, ax0, acy;
    login_avatar_layout(&n, &sp, &ar, &ax0, &acy);
    for (int i = 0; i < n; i++) {
        int ax = ax0 + i * sp;
        int hov = mx >= ax - ar - 8 && mx <= ax + ar + 8 && my >= acy - ar - 8 && my <= acy + ar + 8;
        ui_avatar(ax, acy, ar, user_name_at(i), i == sel_user ? 2 : (hov ? 1 : 0));
    }
    if (n > 0) {
        int si = sel_user; if (si < 0 || si >= n) si = 0;
        int ax = ax0 + si * sp;
        ui_text_fit_c(ax, ly + 126, 128, user_name_at(si), 0xF2F7FF, 2);
    }

    /* password field */
    int fx = lx + 50, fy = ly + 158, fw = 360, fh = 42;
    console_round(fx, fy, fw, fh, 12, 0x081120);
    console_round_border(fx, fy, fw, fh, 12, 1, pcap > 0 ? t->accent : 0x4B78B8, 230);
    console_round_border(fx - 1, fy - 1, fw + 2, fh + 2, 13, 1, t->accent, 48);
    if (pcap == 0) {
        if (blink_on) console_round(fx + 16, fy + 13, 2, 16, 1, 0xDCE9FF);
        ui_text(fx + 25, fy + 17, "Password", 0x7E98BC, 1);
    } else {
        int maxdots = 21;
        int start = pcap > maxdots ? pcap - maxdots : 0;
        int count = pcap - start;
        for (int i = 0; i < count; i++)
            console_circle(fx + 20 + i * 13, fy + 21, 3, 0xDCE9FF);
        if (blink_on) console_round(fx + 16 + count * 13, fy + 13, 2, 16, 1, 0xDCE9FF);
    }

    int msg_y = ly + 207;
    if (login_err[0]) ui_text_fit_c(SW / 2, msg_y, LG_W - 60, login_err, 0xFF9B95, 1);
    else if (!user_has_password()) ui_text_c(SW / 2, msg_y, "No password needed - press Enter or Sign in", 0x8FE0B0, 1);
    else ui_text_c(SW / 2, msg_y, "Press Tab to switch account", 0x8FA9CB, 1);

    int b1x = lx + 50, b2x = lx + 286, by = ly + 226;
    ui_button(b1x, by, 224, 38, "Sign in", UI_BTN_PRIMARY, ui_hover(b1x, by, 224, 38));
    ui_button(b2x, by, 124, 38, "Install", UI_BTN_NORMAL, ui_hover(b2x, by, 124, 38));

    ui_text_c(SW / 2, SH - 26, "CaspianOS v1  |  x86_64", 0x9CB2D0, 1);
    ui_draw_cursor(mx, my);
}

static void login_click(void) {
    login_err[0] = 0;
    int n, sp, ar, ax0, acy;
    login_avatar_layout(&n, &sp, &ar, &ax0, &acy);
    for (int i = 0; i < n; i++) {
        int ax = ax0 + i * sp;
        int dx = mx - ax, dy = my - acy;
        if (dx >= -(ar + 8) && dx <= ar + 8 && dy >= -(ar + 8) && dy <= ar + 8) {
            sel_user = i; pcap = 0; pin[0] = 0;
            user_set_current(user_name_at(sel_user));
            return;
        }
    }
    int lx = lg_x(), ly = lg_y();
    if (hit(lx + 50, ly + 226, 224, 38)) { attempt_login(); return; }
    if (hit(lx + 286, ly + 226, 124, 38)) {
        installer_run();
        users_init();
        settings_load();
        int nu = user_count(); if (sel_user >= nu) sel_user = nu > 0 ? 0 : 0;
        pcap = 0; pin[0] = 0; login_err[0] = 0;
        wall_valid = 0;
        return;
    }
}

/* ------------------------------------------------------------------ */
/* Taskbar                                                             */
/* ------------------------------------------------------------------ */

#define TB_START_X 8
#define TB_START_W 124
#define TB_APPS_X 140
#define TB_CLOCK_AREA 152
#define TB_PIN_W 36
#define TB_PIN_GAP 4
#define MENU_COUNT 5
#define MENU_ROW_H 30
#define MENU_PANEL_W 220
#define CONTROL_W 284
#define CONTROL_H 302
#define NOTIFY_W 280
#define NOTIFY_H 66

static const char *const global_menu_names[MENU_COUNT] = {
    "CaspianOS", "File", "View", "Window", "Help"
};

static int tb_clock_area(void) {
    if (SW < 640) return 90;
    if (SW < 800) return 112;
    return TB_CLOCK_AREA;
}

static int taskbar_vertical(void) {
    return wm_effective_dock_edge() != DOCK_EDGE_BOTTOM;
}

static int pinned_visible_limit(void) {
    if (taskbar_vertical()) {
        int available = (SH - mb_h() - 82) / 40;
        int limit = available - 3;
        if (limit > sm_app_count()) limit = sm_app_count();
        if (limit < 0) limit = 0;
        return limit;
    }
    if (SW < 640) return 3;
    if (SW < 800) return 4;
    return 6;
}

static int pinned_visible_count(void) {
    int n = 0;
    for (int i = 0; i < sm_app_count() && n < pinned_visible_limit(); i++)
        if (pinned_apps & (1u << i)) n++;
    return n;
}

static int pinned_window(int id) {
    if (!wm_is_open(id)) return 0;
    int shown = 0;
    for (int i = 0; i < sm_app_count(); i++)
        if (pinned_apps & (1u << i)) {
            if (shown++ >= pinned_visible_limit()) return 0;
            if (app_window(i) == id) return 1;
        }
    return 0;
}

static int taskbar_window_count(void) {
    int n = 0;
    for (int i = 0; i < WM_MAX; i++)
        if (wm_is_open(i) && !pinned_window(i)) n++;
    if (taskbar_vertical()) {
        int available = (SH - mb_h() - 82) / 40;
        int slots = available - 1 - pinned_visible_count();
        if (slots < 0) slots = 0;
        if (n > slots) n = slots;
    }
    return n;
}

static int taskbar_window_start(void) {
    if (taskbar_vertical())
        return mb_h() + 8 + 44 +
               pinned_visible_count() * 40 + 8;
    int n = pinned_visible_count();
    if (wm_style() == WM_STYLE_WIN10) return 60 + n * 40 + 8;
    return TB_APPS_X + (n ? n * (TB_PIN_W + TB_PIN_GAP) : 0) + 8;
}

static int tb_button_gap(void) { return wm_count() > 8 ? 3 : 6; }
static int tb_btn_w(void) {
    if (taskbar_vertical()) return 36;
    int n = taskbar_window_count();
    if (n <= 0) return 132;
    int gap = tb_button_gap();
    int avail = SW - taskbar_window_start() - tb_clock_area();
    int bw = (avail - (n - 1) * gap) / n;
    if (bw > 132) bw = 132;
    if (bw < 28) bw = 28;
    return bw;
}

static void date_with_tz(char *out) {
    char d[16]; ui_date_short(d);
    int p = 0; out[0] = 0;
    append_str(out, &p, 24, d);
    if (tz_minutes_offset != 0) {
        char tz[12]; ui_timezone_str(tz);
        append_str(out, &p, 24, " ");
        append_str(out, &p, 24, tz);
    }
}

struct task_geom {
    int x, y, w, h, vertical;
    int start_w, start_h, start_x, start_y;
    int pin_start, pin_count, window_start, btn_w, btn_gap;
    int mac, mac_x0, mac_y, mac_pitch, mac_slot_w, mac_slot_h;
};
static void task_geom_get(struct task_geom *g);

static int app_window(int app) {
    int best = -1, best_z = -1;
    if (app < 0 || app >= sm_app_count()) return -1;
    for (int i = 0; i < WM_MAX; i++) {
        if (wm_is_open(i) && !strcmp(wm_title(i), sm_app_window_title(app))) {
            if (i == wm_focused()) return i;
            if (!wm_is_minimized(i)) return i;
            best = i; best_z = i;
        }
    }
    return best_z >= 0 ? best : -1;
}

static int app_for_window(int id) {
    if (!wm_is_open(id)) return -1;
    for (int i = 0; i < sm_app_count(); i++)
        if (!strcmp(wm_title(id), sm_app_window_title(i))) return i;
    return -1;
}

static int task_pin_rect(const struct task_geom *g, int slot, int *x, int *y,
                         int *w, int *h) {
    if (g->mac) {
        if (g->vertical) {
            if (!dock_slot_rect(g->x, g->y, g->w, g->h, wm_effective_dock_edge(),
                                slot + 1, 44, 0, 8, x, y)) return 0;
            if (w) *w = 44;
            if (h) *h = 44;
            return 1;
        }
        if (w) *w = g->mac_slot_w;
        if (h) *h = g->mac_slot_h;
        if (x) *x = g->mac_x0 + (slot + 1) * g->mac_pitch;
        if (y) *y = g->mac_y;
        return 1;
    }
    if (g->vertical) {
        if (!dock_slot_rect(g->x, g->y, g->w, g->h, wm_effective_dock_edge(),
                            slot + 1, 36, 4, 8, x, y)) return 0;
        if (w) *w = 36;
        if (h) *h = 36;
        return 1;
    }
    if (w) *w = TB_PIN_W;
    if (h) *h = 36;
    if (x) *x = g->pin_start + slot * (TB_PIN_W + TB_PIN_GAP);
    if (y) *y = g->y + 6;
    return 1;
}

static int task_window_rect(const struct task_geom *g, int slot,
                            int *x, int *y, int *w, int *h) {
    if (g->mac) {
        if (g->vertical) {
            if (!dock_slot_rect(g->x, g->y, g->w, g->h, wm_effective_dock_edge(),
                                g->pin_count + slot + 1, 44, 0, 8, x, y)) return 0;
            if (w) *w = 44;
            if (h) *h = 44;
            return 1;
        }
        if (w) *w = g->mac_slot_w;
        if (h) *h = g->mac_slot_h;
        if (x) *x = g->mac_x0 + (1 + g->pin_count + slot) * g->mac_pitch;
        if (y) *y = g->mac_y;
        return 1;
    }
    if (g->vertical) {
        if (!dock_slot_rect(g->x, g->y, g->w, g->h, wm_effective_dock_edge(),
                            g->pin_count + slot + 1, 36, 4, 8, x, y)) return 0;
        if (w) *w = 36;
        if (h) *h = 36;
        return 1;
    }
    if (w) *w = g->btn_w;
    if (h) *h = 34;
    if (x) *x = g->window_start + slot * (g->btn_w + g->btn_gap);
    if (y) *y = g->y + 7;
    return 1;
}

static int app_at_taskbar(int x, int y, const struct task_geom *g) {
    for (int app = 0, slot = 0; app < sm_app_count() && slot < g->pin_count; app++) {
        if (!(pinned_apps & (1u << app))) continue;
        int bx, by, bw, bh;
        if (task_pin_rect(g, slot, &bx, &by, &bw, &bh) &&
            x >= bx && x < bx + bw && y >= by && y < by + bh) return app;
        slot++;
    }
    return -1;
}

static int menu_item_count(int menu) {
    if (menu == 0 || menu == 2 || menu == 4) return 5;
    if (menu == 1) return 4;
    if (menu == 3) {
        int ay, ah;
        wm_work_area(0, &ay, 0, &ah);
        int max_rows = (ah - 12) / MENU_ROW_H;
        if (max_rows < 2) max_rows = 2;
        int count = 2 + wm_count();
        return count > max_rows ? max_rows : count;
    }
    return 0;
}

static void menu_layout(int *xs, int *widths) {
    int x = 36;
    int focus = wm_focused();
    const char *active = focus >= 0 ? wm_title(focus) : global_menu_names[0];
    for (int i = 0; i < MENU_COUNT; i++) {
        const char *label = i == 0 ? active : global_menu_names[i];
        int w = ui_text_w(label, 1) + 20;
        if (i == 0 && w > 164) w = 164;
        if (w < 44) w = 44;
        xs[i] = x; widths[i] = w;
        x += w;
    }
}

static void mac_top_icon_rects(int *lp_x, int *cc_x) {
    *cc_x = SW - 206;
    *lp_x = SW - 240;
}

static int menu_hit(int x, int y) {
    if (y < 0 || y >= mb_h()) return -1;
    int xs[MENU_COUNT], widths[MENU_COUNT];
    menu_layout(xs, widths);
    for (int i = 0; i < MENU_COUNT; i++)
        if (x >= xs[i] && x < xs[i] + widths[i]) return i;
    return -1;
}

static void draw_global_menubar(void) {
    if (mb_h() <= 0) return;
    const ui_theme_t *t = ui_theme();
    int mh = mb_h();
    int xs[MENU_COUNT], widths[MENU_COUNT];
    menu_layout(xs, widths);
    if (wm_style() == WM_STYLE_MACOS) {
        console_rect_alpha(0, 0, SW, mh, t->dark ? 0x14161B : 0xFBFBFD, 220);
        console_rect_alpha(0, 0, SW, mh, t->accent, t->dark ? 10 : 7);
        console_rect_alpha(0, mh - 1, SW, 1, t->dark ? 0xFFFFFF : 0x000000, t->dark ? 22 : 34);
        ui_logo(18, 16, 7);
        for (int i = 0; i < MENU_COUNT; i++) {
            const char *label = i == 0 ? (wm_focused() >= 0 ? wm_title(wm_focused()) : global_menu_names[0]) : global_menu_names[i];
            int hov = menu_open == i || (ui_mouse_y() < mh && ui_hover(xs[i] + 8, 0, widths[i] - 4, mh));
            if (hov) console_round_alpha(xs[i] + 10, 4, widths[i] - 4, mh - 8, 7,
                                         t->dark ? 0xFFFFFF : 0x000000, t->dark ? 30 : 18);
            uint32_t fg = i == 0 ? (t->dark ? 0xFFFFFF : 0x111318)
                                 : (hov ? t->accent_hi : (t->dark ? 0xD6DAE2 : 0x30343C));
            ui_text_fit(xs[i] + 14, 11, widths[i] - 10, label, fg, 1);
        }
        int lp_x, cc_x;
        mac_top_icon_rects(&lp_x, &cc_x);
        if (ui_hover(lp_x, 4, 24, 24))
            console_round_alpha(lp_x, 4, 24, 24, 7, t->dark ? 0xFFFFFF : 0x000000, t->dark ? 30 : 16);
        if (launchpad_open)
            console_round_alpha(lp_x, 4, 24, 24, 7, t->accent, 90);
        ui_icon(UI_ICON_LAUNCHPAD, lp_x + 3, 8, 18);
        if (control_open || ui_hover(cc_x, 4, 24, 24))
            console_round_alpha(cc_x, 4, 24, 24, 7, t->dark ? 0xFFFFFF : 0x000000, t->dark ? 30 : 16);
        ui_icon(UI_ICON_CALENDAR, cc_x + 4, 8, 16);
        char ds[20]; ui_date_short(ds);
        char ts[12]; ui_time_str(ts, 0);
        char right[40]; int p = 0; right[0] = 0;
        append_str(right, &p, 40, ds);
        append_str(right, &p, 40, "  ");
        append_str(right, &p, 40, ts);
        ui_text_r(SW - 12, 11, right, t->dark ? 0xF2F4F8 : 0x1D1F24, 1);
        return;
    }
    console_rect_alpha(0, 0, SW, mh, t->dark ? 0x101A2B : 0xF7F9FC, 248);
    console_rect_alpha(0, mh - 1, SW, 1, t->dark ? 0x000000 : 0x9AA8BA, 55);
    ui_logo(17, 16, 8);
    for (int i = 0; i < MENU_COUNT; i++) {
        const char *label = i == 0 ? (wm_focused() >= 0 ? wm_title(wm_focused()) : global_menu_names[0]) : global_menu_names[i];
        int hov = menu_open == i || (ui_mouse_y() < mh && ui_hover(xs[i], 0, widths[i], mh));
        if (hov) console_round(xs[i] + 2, 3, widths[i] - 4, mh - 6, 6, t->surface2);
        ui_text_fit(xs[i] + 10, 11, widths[i] - 20, label, t->text, 1);
    }
    int clock_x = SW - 90;
    if (SW > 520) {
        char ts[9]; ui_time_str(ts, 0);
        ui_text_r(clock_x, 11, ts, t->text_dim, 1);
        int bx = SW - 28, by = 4;
        int hov = control_open || ui_hover(bx, by, 24, 24);
        if (hov) console_round(bx, by, 24, 24, 6, t->surface2);
        ui_icon(UI_ICON_CALENDAR, bx + 4, by + 4, 16);
    }
}

static void menu_item_label(int menu, int item, char *out, int max) {
    static const char *const app_items[] = { "About This System", "Settings", "Log Out", "Restart", "Shut Down" };
    static const char *const focused_app_items[] = {
        "Settings", "Minimize Window", "Maximize Window", "Close Window", "About CaspianOS"
    };
    static const char *const file_items[] = { "New Terminal", "Open Files", "New Notepad", "Open Clock" };
    static const char *const view_items[] = { "Show Desktop", "Refresh Desktop", "Display Settings", "Open Wallpaper Settings", "Toggle Light/Dark" };
    static const char *const help_items[] = { "Open Clock", "Open Calendar", "System Monitor", "About CaspianOS", "CaspianOS Help" };
    const char *s = "";
    if (menu == 0) {
        int focused = wm_focused();
        if (focused < 0) s = app_items[item];
        else if (item == 2 && wm_is_maximized(focused)) s = "Restore Window";
        else s = focused_app_items[item];
    }
    else if (menu == 1) s = file_items[item];
    else if (menu == 2) s = view_items[item];
    else if (menu == 3) {
        if (item == 0) s = "Minimize All";
        else if (item == 1) s = "Restore All";
        else {
            int n = 0;
            for (int i = 0; i < WM_MAX; i++) {
                if (!wm_is_open(i)) continue;
                if (n++ == item - 2) { s = wm_title(i); break; }
            }
        }
    } else if (menu == 4) s = help_items[item];
    scpy(out, s, max);
}

static void menu_geometry(int menu, int *x, int *y, int *w, int *h) {
    int xs[MENU_COUNT], widths[MENU_COUNT];
    menu_layout(xs, widths);
    *w = menu == 3 ? 250 : MENU_PANEL_W;
    int n = menu_item_count(menu);
    *h = n * MENU_ROW_H + 12;
    *x = xs[menu];
    if (*x + *w > SW - 8) *x = SW - *w - 8;
    if (*x < 4) *x = 4;
    *y = mb_h() - 2;
}

static void draw_menu_dropdown(void) {
    if (menu_open < 0 || mb_h() <= 0) return;
    const ui_theme_t *t = ui_theme();
    int x, y, w, h;
    menu_geometry(menu_open, &x, &y, &w, &h);
    console_shadow(x, y, w, h, 10, 5, 12, t->dark ? 120 : 60);
    console_round(x, y, w, h, 10, t->menu);
    console_round_border(x, y, w, h, 10, 1, t->menu_border, 255);
    for (int i = 0; i < menu_item_count(menu_open); i++) {
        int iy = y + 6 + i * MENU_ROW_H;
        int hov = ui_hover(x + 4, iy, w - 8, MENU_ROW_H - 1);
        int selected = i == menu_selected;
        if (hov || selected) console_round(x + 4, iy, w - 8, MENU_ROW_H - 1, 6, t->accent_soft);
        if (selected) console_round_border(x + 4, iy, w - 8, MENU_ROW_H - 1, 6, 1, t->accent, 170);
        char label[48]; menu_item_label(menu_open, i, label, sizeof(label));
        ui_text_fit(x + 16, iy + 9, w - 48, label, (hov || selected) ? t->text : t->text_dim, 1);
        if (menu_open == 3 && i >= 2) {
            int id = -1, n = 0;
            for (int j = 0; j < WM_MAX; j++) {
                if (wm_is_open(j) && n++ == i - 2) { id = j; break; }
            }
            if (id >= 0 && id == wm_focused()) console_circle(x + w - 18, iy + 14, 3, t->accent);
        }
    }
}

static void control_geometry(int *x, int *y, int *w, int *h) {
    int ax, ay, aw, ah;
    wm_work_area(&ax, &ay, &aw, &ah);
    *w = CONTROL_W; *h = CONTROL_H;
    if (*w > aw - 16) *w = aw - 16;
    if (*h > ah - 12) *h = ah - 12;
    *x = ax + aw - *w - 8;
    *y = ay + 5;
}

static void draw_control_panel(void) {
    if (!control_open) return;
    const ui_theme_t *t = ui_theme();
    int x, y, w, h;
    control_geometry(&x, &y, &w, &h);
    console_shadow(x, y, w, h, 14, 7, 16, t->dark ? 125 : 65);
    ui_card(x, y, w, h, 14);
    ui_text(x + 18, y + 16, "TODAY", t->text_mute, 1);
    char ts[16]; ui_time_str(ts, 1);
    ui_text(x + 18, y + 42, ts, t->text, 3);
    char ds[48]; ui_date_long(ds);
    ui_text_fit(x + 18, y + 78, w - 36, ds, t->text_dim, 1);
    char tz[12]; ui_timezone_str(tz);
    ui_text(x + 18, y + 98, tz, t->accent_hi, 1);
    ui_separator(x + 16, y + 122, w - 32);
    ui_text(x + 18, y + 136, "QUICK ACTIONS", t->text_mute, 1);
    int gap = 8, bw = (w - 44) / 2;
    ui_button(x + 16, y + 156, bw, 34, "Calendar", UI_BTN_NORMAL,
              ui_hover(x + 16, y + 156, bw, 34));
    ui_button(x + 24 + bw, y + 156, bw, 34, "Clock", UI_BTN_NORMAL,
              ui_hover(x + 24 + bw, y + 156, bw, 34));
    ui_button(x + 16, y + 198, w - 32, 34, "Settings", UI_BTN_SOFT,
              ui_hover(x + 16, y + 198, w - 32, 34));
    ui_separator(x + 16, y + 244, w - 32);
    ui_text(x + 18, y + 258, "NOTIFICATIONS", t->text_mute, 1);
    ui_text_fit(x + 18, y + 276, w - 36,
                notification_text[0] ? notification_text : "No new notifications",
                t->text_dim, 1);
    (void)gap;
}

static void draw_notification(void) {
    if (!notification_text[0] || pit_ticks() >= notification_until) {
        notification_shown = 0;
        return;
    }
    notification_shown = 1;
    const ui_theme_t *t = ui_theme();
    int w = NOTIFY_W, h = NOTIFY_H;
    if (w > SW - 16) w = SW - 16;
    int ax, ay, aw, ah;
    wm_work_area(&ax, &ay, &aw, &ah);
    int x = ax + aw - w - 12, y = ay + ah - h - 12;
    console_shadow(x, y, w, h, 12, 5, 12, t->dark ? 120 : 55);
    ui_card(x, y, w, h, 12);
    ui_icon(UI_ICON_LOGO, x + 12, y + 12, 20);
    ui_text(x + 40, y + 12, "CaspianOS", t->text, 1);
    ui_text_fit(x + 40, y + 32, w - 54, notification_text, t->text_dim, 1);
}

static void draw_vertical_dock(void) {
    const ui_theme_t *t = ui_theme();
    struct task_geom g;
    int focused = wm_focused();
    int pin_slot = 0;
    task_geom_get(&g);
    console_rect_alpha(g.x, g.y, g.w, g.h, t->dark ? 0x0A1424 : 0xF7F9FD, 226);
    console_rect_alpha(wm_dock_edge() == DOCK_EDGE_LEFT ? g.x + g.w - 1 : g.x,
                       g.y, 1, g.h, t->dark ? 0x8FB6EA : 0xAAB8CB, 90);

    console_round_alpha(g.start_x, g.start_y, g.start_w, g.start_h, 12,
                        start_open ? t->accent_soft2 : t->surface2, 245);
    if (start_open)
        console_round_border(g.start_x, g.start_y, g.start_w, g.start_h, 12,
                             1, t->accent, 190);
    ui_logo(g.start_x + g.start_w / 2, g.start_y + g.start_h / 2, 12);

    for (int app = 0; app < sm_app_count() && pin_slot < g.pin_count; app++) {
        if (!(pinned_apps & (1u << app))) continue;
        int x, y, w, h;
        int id = app_window(app);
        if (!task_pin_rect(&g, pin_slot, &x, &y, &w, &h)) break;
        if (id >= 0 && id == focused)
            console_round(x, y, w, h, 10, t->accent_soft2);
        else if (ui_hover(x, y, w, h))
            console_round(x, y, w, h, 10, t->surface2);
        int icon_size = ui_hover(x, y, w, h) ? 26 : 22;
        ui_icon(sm_app_icon(app), x + (w - icon_size) / 2,
                y + (h - icon_size) / 2, icon_size);
        if (id >= 0) {
            int mark_x = wm_dock_edge() == DOCK_EDGE_RIGHT ? x + w - 3 : x;
            console_round(mark_x, y + h / 2 - 5, 3, 10, 1,
                          id == focused ? t->accent : t->text_mute);
        }
        pin_slot++;
    }

    int visible_windows = 0;
    int bx, by, bw, bh;
    for (int i = 0; i < WM_MAX && visible_windows < taskbar_window_count(); i++) {
        if (!wm_is_open(i) || pinned_window(i)) continue;
        if (!task_window_rect(&g, visible_windows, &bx, &by, &bw, &bh)) break;
        int isf = i == focused, min = wm_is_minimized(i);
        if (isf) console_round(bx, by, bw, bh, 10, t->accent_soft2);
        else if (ui_hover(bx, by, bw, bh)) console_round(bx, by, bw, bh, 10, t->surface2);
        int icon = wm_icon(i);
        if (icon >= 0) ui_icon(icon, bx + (bw - 22) / 2, by + (bh - 22) / 2, 22);
        else ui_text_fit_c(bx + bw / 2, by + (bh - 8) / 2, bw - 4,
                           wm_title(i), t->text, 1);
        if (isf || !min) {
            int mark_x = wm_dock_edge() == DOCK_EDGE_RIGHT ? bx + bw - 3 : bx;
            console_round(mark_x, by + bh / 2 - 5, 3, 10, 1,
                          isf ? t->accent : t->text_mute);
        }
        visible_windows++;
    }
    char ts[9]; ui_time_str(ts, 0);
    ui_text_c(g.x + g.w / 2, g.y + g.h - 26, ts, t->text, 1);
}

static void draw_dock_mac(void) {
    const ui_theme_t *t = ui_theme();
    struct task_geom g;
    task_geom_get(&g);
    int focused = wm_focused();
    int eff = wm_effective_dock_edge();
    int win_n = taskbar_window_count();
    int slots = 1 + g.pin_count + win_n;
    if (slots < 1) slots = 1;

    int bx, by, bw, bh;
    if (g.vertical) {
        bx = g.x + 6;
        bw = g.w - 12;
        by = g.start_y - 4;
        bh = slots * 44 + 8;
        if (by + bh > SH - 4) bh = SH - 4 - by;
    } else {
        int pad = g.mac_slot_w >= 40 ? 10 : 8;
        int gap = g.mac_pitch - g.mac_slot_w;
        bx = g.mac_x0 - pad;
        bw = slots * g.mac_slot_w + (slots - 1) * gap + 2 * pad;
        by = SH - WM_TASKBAR_H + 3;
        bh = 42;
    }
    if (bh < 20) bh = 20;
    console_reset_clip();
    console_shadow(bx, by, bw, bh, 18, 4, 12, t->dark ? 130 : 60);
    console_round_alpha(bx, by, bw, bh, 18,
                        t->dark ? 0x24272F : 0xFFFFFF, t->dark ? 202 : 192);
    console_round_border(bx, by, bw, bh, 18, 1,
                         t->dark ? 0xFFFFFF : 0x000000, t->dark ? 42 : 34);
    console_rect_alpha(bx + 18, by + 1, bw - 36, 1, 0xFFFFFF, t->dark ? 26 : 130);

    /* Launchpad button in the first slot (there is no Start button on macOS). */
    {
        int x = g.start_x, y = g.start_y, w = g.start_w, h = g.start_h;
        int hov = ui_hover(x, y, w, h);
        if (launchpad_open)
            console_round(x, y, w, h, 12, t->accent_soft2);
        else if (hov)
            console_round_alpha(x, y, w, h, 12, t->dark ? 0xFFFFFF : 0x000000, t->dark ? 34 : 18);
        int isz = hov ? 32 : 28;
        ui_icon_c(UI_ICON_LAUNCHPAD, x + w / 2, y + h / 2, isz);
    }

    int pin_slot = 0;
    for (int app = 0; app < sm_app_count() && pin_slot < g.pin_count; app++) {
        if (!(pinned_apps & (1u << app))) continue;
        int x, y, w, h;
        if (!task_pin_rect(&g, pin_slot, &x, &y, &w, &h)) break;
        int id = app_window(app);
        int hov = ui_hover(x, y, w, h);
        int isf = id >= 0 && id == focused;
        if (hov || isf)
            console_round(x, y, w, h, 13, isf ? t->accent_soft2 : t->surface2);
        int isz = hov ? 33 : 30;
        if (w < 38 && isz > w - 6) isz = w - 6;
        ui_icon_c(sm_app_icon(app), x + w / 2, y + h / 2, isz);
        if (id >= 0) {
            if (g.vertical) {
                int mx0 = eff == DOCK_EDGE_RIGHT ? g.x + g.w - 6 : g.x + 4;
                console_circle(mx0, y + h / 2, 2, isf ? t->accent : t->text_mute);
            } else {
                console_circle(x + w / 2, y + h - 2, 2, isf ? t->accent : t->text_mute);
            }
        }
        pin_slot++;
    }

    int visible_windows = 0;
    int cap = taskbar_window_count();
    for (int i = 0; i < WM_MAX && visible_windows < cap; i++) {
        if (!wm_is_open(i) || pinned_window(i)) continue;
        int x, y, w, h;
        if (!task_window_rect(&g, visible_windows, &x, &y, &w, &h)) break;
        int isf = i == focused, min = wm_is_minimized(i);
        int hov = ui_hover(x, y, w, h);
        if (hov || isf)
            console_round(x, y, w, h, 13, isf ? t->accent_soft2 : t->surface2);
        int icon = wm_icon(i);
        int isz = hov ? 31 : 28;
        if (w < 38 && isz > w - 6) isz = w - 6;
        if (icon >= 0) ui_icon_c(icon, x + w / 2, y + h / 2, isz);
        else ui_text_fit_c(x + w / 2, y + (h - 8) / 2, w - 4, wm_title(i),
                           min ? t->text_dim : t->text, 1);
        if (!min) {
            if (g.vertical) {
                int mx0 = eff == DOCK_EDGE_RIGHT ? g.x + g.w - 6 : g.x + 4;
                console_circle(mx0, y + h / 2, 2, isf ? t->accent : t->text_mute);
            } else {
                console_circle(x + w / 2, y + h - 2, 2, isf ? t->accent : t->text_mute);
            }
        }
        visible_windows++;
    }
}

static void draw_taskbar_win10(void) {
    (void)ui_theme();
    int by = SH - WM_TASKBAR_H;
    struct task_geom g;
    task_geom_get(&g);
    int focused = wm_focused();
    console_reset_clip();
    console_rect(0, by, SW, WM_TASKBAR_H, 0x121317);
    console_rect_alpha(0, by, SW, WM_TASKBAR_H, 0x2A2C33, 120);
    console_rect(0, by, SW, 1, 0x3A3C46);
    console_rect_alpha(0, by + 1, SW, 1, 0x000000, 50);

    /* Start button (flat, left edge). */
    {
        int sx = g.start_x, sy = g.start_y, sw = g.start_w, sh = g.start_h;
        int hov = ui_hover(sx, sy, sw, sh);
        if (start_open) console_rect(sx, sy, sw, sh, 0x2B2D36);
        else if (hov) console_rect_alpha(sx, sy, sw, sh, 0xFFFFFF, 20);
        uint32_t col = start_open ? 0xFFFFFF : 0xF2F5FA;
        int cx = sx + sw / 2, cy = sy + sh / 2;
        console_rect(cx - 8, cy - 8, 7, 7, col);
        console_rect(cx + 1, cy - 8, 7, 7, col);
        console_rect(cx - 8, cy + 1, 7, 7, col);
        console_rect(cx + 1, cy + 1, 7, 7, col);
        if (start_open) console_rect(sx, sy + sh, sw, 2, 0x4CC2FF);
    }

    /* pinned launchers */
    int pin_slot = 0;
    for (int app = 0; app < sm_app_count() && pin_slot < g.pin_count; app++) {
        if (!(pinned_apps & (1u << app))) continue;
        int x, y, w, h;
        if (!task_pin_rect(&g, pin_slot, &x, &y, &w, &h)) break;
        int id = app_window(app);
        int hov = ui_hover(x, y, w, h);
        int isf = id >= 0 && id == focused;
        if (hov || isf) console_rect(x, y, w, h, hov ? 0x2A2C35 : 0x23252D);
        ui_icon_c(sm_app_icon(app), x + w / 2, y + h / 2, 20);
        if (id >= 0) {
            console_rect(x + w / 2 - 8, y + h - 3, 16, 2, isf ? 0x4CC2FF : 0x8A8FA0);
            if (hov) console_rect(x, y + h - 1, w, 1, 0x4CC2FF);
        }
        pin_slot++;
    }

    /* unpinned running windows */
    int visible_windows = 0;
    int cap = taskbar_window_count();
    for (int i = 0; i < WM_MAX && visible_windows < cap; i++) {
        if (!wm_is_open(i) || pinned_window(i)) continue;
        int x, y, w, h;
        if (!task_window_rect(&g, visible_windows, &x, &y, &w, &h)) break;
        int hov = ui_hover(x, y, w, h);
        int isf = i == focused;
        int min = wm_is_minimized(i);
        uint32_t bg = isf ? 0x292C36 : (hov ? 0x23252D : 0x191A1F);
        console_rect(x, y, w, h, bg);
        if (isf) console_rect_alpha(x, y, w, h, 0x4CC2FF, 24);
        int icon = wm_icon(i);
        int isz = 20;
        int need = (icon >= 0 ? 8 + isz + 6 : 10) + 6;
        int show_text = (w - need) >= 46;
        int ix = x + 8, tx = x + 10;
        if (icon >= 0) {
            if (!show_text) ix = x + (w - isz) / 2;
            tx = ix + isz + 6;
            ui_icon(icon, ix, y + (h - isz) / 2, isz);
        }
        if (show_text) {
            uint32_t tf = min ? 0x8A8FA0 : 0xE8ECF5;
            ui_text_fit(tx, y + (h - 8) / 2, x + w - tx - 6, wm_title(i), tf, 1);
        }
        console_rect(x, y + h - 3, w, 3, isf ? 0x4CC2FF : (min ? 0x565B6D : 0x7C8294));
        visible_windows++;
    }

    /* clock */
    char ts[9]; ui_time_str(ts, 0);
    char ds[24]; date_with_tz(ds);
    int rx = SW - 12;
    int clock_w = tb_clock_area();
    console_rect(SW - clock_w - 6, by + 12, 1, 24, 0x343641);
    ui_text_r(rx, by + 9, ts, 0xFFFFFF, 2);
    ui_text_fit_r(rx, by + 29, clock_w - 10, ds, 0xB8BDCC, 1);
}

static void draw_taskbar(void) {
    const ui_theme_t *t = ui_theme();
    if (wm_style() == WM_STYLE_WIN10) { draw_taskbar_win10(); return; }
    if (wm_style() == WM_STYLE_MACOS) { draw_dock_mac(); return; }
    if (taskbar_vertical()) {
        draw_vertical_dock();
        return;
    }
    int by = SH - WM_TASKBAR_H;
    console_reset_clip();
    console_round_alpha(8, by + 3, SW - 16, WM_TASKBAR_H - 6, 14,
                        t->dark ? 0x0A1424 : 0xF7F9FD, 238);
    console_round_border(8, by + 3, SW - 16, WM_TASKBAR_H - 6, 14,
                         1, t->dark ? 0x8FB6EA : 0xAAB8CB, 70);

    /* start button */
    int sx = TB_START_X, sy = by + 7, sw = TB_START_W, sh = 34;
    int shov = ui_hover(sx, sy, sw, sh);
    uint32_t sfill = start_open ? t->accent_soft2 : (shov ? t->accent_soft2 : t->accent_soft);
    uint32_t sfg = (start_open || shov) ? t->text : t->accent_hi;
    if (t->dark) sfg = (start_open || shov) ? 0xFFFFFF : ui_mix(t->accent, 0xFFFFFF, 118);
    console_round(sx, sy, sw, sh, 11, sfill);
    console_round_border(sx, sy, sw, sh, 11, 1, t->accent, (start_open || shov) ? 190 : 105);
    ui_logo(sx + 19, sy + 17, 9);
    ui_text(sx + 35, sy + 9, "Start", sfg, 2);

    /* pinned launchers also represent their running windows */
    int bx = TB_APPS_X, pin_n = 0;
    int focused = wm_focused();
    for (int app = 0; app < sm_app_count() && pin_n < pinned_visible_limit(); app++) {
        if (!(pinned_apps & (1u << app))) continue;
        int id = app_window(app);
        int hov = ui_hover(bx, by + 6, TB_PIN_W, 36);
        int isf = id >= 0 && id == focused;
        if (isf) console_round(bx, by + 6, TB_PIN_W, 36, 9, t->accent_soft2);
        else if (hov) console_round(bx, by + 6, TB_PIN_W, 36, 9, t->surface2);
        int pin_size = hov ? 24 : 20;
        ui_icon(sm_app_icon(app), bx + (TB_PIN_W - pin_size) / 2,
                by + 6 + (36 - pin_size) / 2, pin_size);
        if (id >= 0)
            console_round(bx + TB_PIN_W / 2 - 8, by + 41, 16, 3, 2, isf ? t->accent : t->text_mute);
        bx += TB_PIN_W + TB_PIN_GAP;
        pin_n++;
    }

    /* unpinned open windows */
    int bw = tb_btn_w(), gap = tb_button_gap();
    bx = taskbar_window_start();
    for (int i = 0; i < WM_MAX; i++) {
        if (!wm_is_open(i) || pinned_window(i)) continue;
        int hov = ui_hover(bx, by + 7, bw, 34);
        int isf = (i == focused);
        int min = wm_is_minimized(i);
        if (isf) {
            console_round_alpha(bx, by + 7, bw, 34, 10, t->accent_soft2, 255);
            console_round_border(bx, by + 7, bw, 34, 10, 1, t->accent, 110);
        } else if (hov) {
            console_round(bx, by + 7, bw, 34, 10, t->surface2);
        } else {
            console_round_alpha(bx, by + 7, bw, 34, 10, t->dark ? 0xFFFFFF : 0x000000, t->dark ? 15 : 10);
        }
        int icon = wm_icon(i);
        int isz = bw >= 100 ? 22 : 18;
        int need = (icon >= 0 ? (8 + isz + 6) : 10) + 6;
        int show_text = (bw - need) >= 40;
        int ix = bx + 8, tx = bx + 10;
        if (icon >= 0) {
            if (!show_text) ix = bx + (bw - isz) / 2;
            tx = ix + isz + 6;
            ui_icon(icon, ix, by + 7 + (34 - isz) / 2, isz);
        }
        uint32_t tf = isf ? t->text : (min ? t->text_mute : t->text_dim);
        if (hov && !isf) tf = t->text;
        int avail = bx + bw - tx - 6;
        if (show_text && avail > 0) ui_text_fit(tx, by + 7 + (34 - 8) / 2, avail, wm_title(i), tf, 1);
        if (isf) console_round(bx + bw / 2 - 10, by + 40, 20, 3, 2, t->accent);
        else if (!min) console_round_alpha(bx + bw / 2 - 4, by + 40, 8, 3, 2, t->text_mute, 210);
        else console_round_alpha(bx + bw / 2 - 4, by + 40, 8, 2, 1, t->text_mute, 120);
        bx += bw + gap;
    }

    /* clock */
    char ts[9]; ui_time_str(ts, 0);
    char ds[24]; date_with_tz(ds);
    int rx = SW - 12;
    ui_text_r(rx, by + 8, ts, t->text, 2);
    ui_text_fit_r(rx, by + 29, tb_clock_area() - 8, ds, t->text_dim, 1);
}

/* ------------------------------------------------------------------ */
/* Desktop drawing and input                                           */
/* ------------------------------------------------------------------ */

static void task_geom_get(struct task_geom *g) {
    int eff = wm_effective_dock_edge();
    g->vertical = taskbar_vertical();
    g->mac = wm_style() == WM_STYLE_MACOS;
    dock_bounds(SW, SH, mb_h(), eff, &g->x, &g->y, &g->w, &g->h);
    g->pin_count = pinned_visible_count();
    g->mac_x0 = 0; g->mac_y = 0; g->mac_pitch = 0; g->mac_slot_w = 0; g->mac_slot_h = 0;
    if (g->mac) {
        if (g->vertical) {
            g->start_w = g->start_h = 44;
            dock_slot_rect(g->x, g->y, g->w, g->h, eff, 0, 44, 0, 8,
                           &g->start_x, &g->start_y);
            g->pin_start = g->y + 8;
            g->window_start = 0;
            g->btn_w = 44; g->btn_gap = 0;
        } else {
            int pin_n = pinned_visible_count();
            int win_n = taskbar_window_count();
            int total = 1 + pin_n + win_n;
            int sw = 40, gap = 6, pad = 10;
            int tw = pad * 2 + total * sw + (total - 1) * gap;
            if (tw > SW - 16) { sw = 34; gap = 4; pad = 8; tw = pad * 2 + total * sw + (total - 1) * gap; }
            if (tw > SW - 8) { gap = 2; tw = pad * 2 + total * sw + (total - 1) * gap; }
            if (tw > SW - 4) tw = SW > 4 ? SW - 4 : SW;
            g->mac_x0 = (SW - tw) / 2 + pad;
            g->mac_y = SH - WM_TASKBAR_H + 5;
            g->mac_pitch = sw + gap;
            g->mac_slot_w = sw;
            g->mac_slot_h = 38;
            g->start_x = g->mac_x0; g->start_y = g->mac_y;
            g->start_w = sw; g->start_h = 38;
            g->pin_start = g->mac_x0 + g->mac_pitch;
            g->window_start = g->mac_x0 + (1 + pin_n) * g->mac_pitch;
            g->btn_w = sw; g->btn_gap = gap;
        }
        return;
    }
    if (g->vertical) {
        g->start_w = g->start_h = 48;
        dock_slot_rect(g->x, g->y, g->w, g->h, eff,
                       0, g->start_w, 0, 8, &g->start_x, &g->start_y);
        g->pin_start = g->y + 56;
        g->window_start = taskbar_window_start();
        g->btn_w = 36; g->btn_gap = 4;
    } else if (wm_style() == WM_STYLE_WIN10) {
        g->start_x = 4; g->start_y = g->y + 4;
        g->start_w = 48; g->start_h = 40;
        g->pin_start = 60;
        g->window_start = taskbar_window_start();
        g->btn_w = tb_btn_w();
        g->btn_gap = tb_button_gap();
    } else {
        g->start_x = TB_START_X; g->start_y = g->y + 7;
        g->start_w = TB_START_W; g->start_h = 34;
        g->pin_start = TB_APPS_X;
        g->window_start = taskbar_window_start();
        g->btn_w = tb_btn_w();
        g->btn_gap = tb_button_gap();
    }
}

static int win_body_at(int x, int y) {
    int id = wm_hit_id(x, y);
    if (id < 0) return -1;
    int wx, wy, ww, wh;
    if (!wm_rect(id, &wx, &wy, &ww, &wh)) return -1;
    if (y < wy + WM_TITLE_H) return -2; /* title bar: no app hover */
    return id;
}

static int desk_file_at(int x, int y) {
    if (wm_hit_id(x, y) >= 0) return -1;
    for (int i = 0; i < df_cnt; i++) {
        int fx, fy;
        desk_file_rect(i, &fx, &fy);
        if (x >= fx && x < fx + 100 && y >= fy && y < fy + 82) return i;
    }
    return -1;
}

static int top_hover_key(int x, int y) {
    int mh = mb_h();
    if (mh <= 0 || y < 0 || y >= mh) return -1;
    if (wm_style() == WM_STYLE_MACOS) {
        int lp_x, cc_x;
        mac_top_icon_rects(&lp_x, &cc_x);
        if (x >= lp_x - 2 && x < lp_x + 26) return 100;
        if (x >= cc_x - 2 && x < cc_x + 26) return 101;
    } else if (SW > 520 && x >= SW - 36) {
        return 102;
    }
    int m = menu_hit(x, y);
    if (m < 0 && x < 36) m = 0;
    return m;
}

static int dock_hover_key(int x, int y) {
    if (!dock_contains(x, y, SW, SH, mb_h(), wm_effective_dock_edge())) return -1;
    struct task_geom g;
    task_geom_get(&g);
    if (x >= g.start_x && y >= g.start_y && x < g.start_x + g.start_w && y < g.start_y + g.start_h)
        return 1;
    int app = app_at_taskbar(x, y, &g);
    if (app >= 0) return 2 + app;
    int slot = 0, bx, by, bw, bh;
    for (int i = 0; i < WM_MAX; i++) {
        if (!wm_is_open(i) || pinned_window(i)) continue;
        if (!task_window_rect(&g, slot, &bx, &by, &bw, &bh)) break;
        if (x >= bx && x < bx + bw && y >= by && y < by + bh) return 100 + slot;
        slot++;
    }
    return 99;
}

static void draw_desktop_layers(void) {
    draw_desktop_files();
    wm_draw_all();
    draw_taskbar();
    draw_global_menubar();
    draw_control_panel();
    if (start_open) draw_start_menu();
    draw_context_menu();
    draw_menu_dropdown();
    draw_notification();
}

static void draw_desktop(void) {
    ui_cursor_invalidate();
    console_reset_clip();
    if (launchpad_open) {
        draw_launchpad();
        console_reset_clip();
        ui_draw_cursor(mx, my);
        return;
    }
    draw_wallpaper_now();
    draw_desktop_layers();
    console_reset_clip();
    ui_draw_cursor(mx, my);
}

static int redraw_desktop_chrome(int top, int bottom,
                                 console_rect_t *rects, int *count) {
    if (!top && !bottom) return 1;
    if (!ensure_wallpaper()) return 0;
    if (top && mb_h() > 0) {
        int mh = mb_h();
        console_blit_region(wall_cache, SW, 0, 0, SW, mh);
        draw_global_menubar();
        rects[(*count)++] = (console_rect_t){ 0, 0, SW, mh };
    }
    if (bottom) {
        int x, y, w, h;
        dock_bounds(SW, SH, mb_h(), wm_effective_dock_edge(), &x, &y, &w, &h);
        /* This repaint only restores wallpaper, so a window over the dock
           would be wiped. Ask for a full redraw in that case. */
        for (int i = 0; i < WM_MAX; i++) {
            int wx, wy, ww, wh;
            if (!wm_is_open(i) || wm_is_minimized(i) || !wm_rect(i, &wx, &wy, &ww, &wh)) continue;
            if (wx < x + w && wx + ww > x && wy < y + h && wy + wh > y) return 0;
        }
        /* The source pointer must start at the same spot as the destination;
           passing wall_cache alone copied the TOP of the wallpaper down here. */
        console_blit_region(wall_cache + (size_t)y * SW + x, SW, x, y, w, h);
        draw_taskbar();
        rects[(*count)++] = (console_rect_t){ x, y, w, h };
    }
    return 1;
}

static void run_global_menu_action(int menu, int item) {
    menu_open = -1;
    control_open = 0;
    if (menu == 0) {
        int focused = wm_focused();
        if (focused < 0) {
            if (item == 0) aboutwin_open();
            else if (item == 1) setwin_open();
            else if (item == 2) do_logout();
            else if (item == 3) do_reboot();
            else if (item == 4) do_shutdown();
        } else {
            if (item == 0) setwin_open();
            else if (item == 1) wm_minimize(focused);
            else if (item == 2) wm_maximize(focused);
            else if (item == 3) wm_close(focused);
            else if (item == 4) aboutwin_open();
        }
    } else if (menu == 1) {
        if (item == 0) termwin_open();
        else if (item == 1) fmwin_open();
        else if (item == 2) notepad_open();
        else if (item == 3) clockwin_open();
    } else if (menu == 2) {
        if (item == 0) {
            for (int i = 0; i < WM_MAX; i++) if (wm_is_open(i)) wm_minimize(i);
            gui_notify("All windows minimized");
        } else if (item == 1) {
            scan_desktop_files(); wall_valid = 0;
            gui_notify("Desktop refreshed");
        } else if (item == 2 || item == 3) setwin_open();
        else if (item == 4) setwin_toggle_theme();
    } else if (menu == 3) {
        if (item == 0) {
            for (int i = 0; i < WM_MAX; i++) if (wm_is_open(i)) wm_minimize(i);
        } else if (item == 1) {
            for (int i = 0; i < WM_MAX; i++) if (wm_is_open(i)) wm_restore(i);
        } else {
            int n = 0;
            for (int i = 0; i < WM_MAX; i++) {
                if (!wm_is_open(i)) continue;
                if (n++ == item - 2) { wm_restore(i); wm_focus(i); break; }
            }
        }
    } else if (menu == 4) {
        if (item == 0) clockwin_open();
        else if (item == 1) calendar_open();
        else if (item == 2) taskman_open();
        else if (item == 3) aboutwin_open();
        else if (item == 4) helpwin_open();
    }
}

static int handle_menu_click(void) {
    int mh = mb_h();
    if (menu_open >= 0 && mh > 0) {
        int x, y, w, h;
        menu_geometry(menu_open, &x, &y, &w, &h);
        if (hit(x, y, w, h)) {
            int item = (my - y - 6) / MENU_ROW_H;
            if (item >= 0 && item < menu_item_count(menu_open))
                run_global_menu_action(menu_open, item);
            return 1;
        }
    }
    if (mh > 0 && my < mh) {
        if (wm_style() == WM_STYLE_MACOS) {
            int lp_x, cc_x;
            mac_top_icon_rects(&lp_x, &cc_x);
            if (hit(lp_x, 4, 24, 24)) { launchpad_toggle(); return 1; }
            if (hit(cc_x, 4, 24, 24)) { control_open = !control_open; menu_open = -1; return 1; }
        }
        if (SW > 520 && mx >= SW - 36) {
            control_open = !control_open;
            menu_open = -1;
            return 1;
        }
        int selected = menu_hit(mx, my);
        if (selected < 0 && mx < 36) selected = 0;
        if (selected >= 0) {
            menu_open = menu_open == selected ? -1 : selected;
            menu_selected = -1;
            control_open = 0;
        } else {
            menu_open = -1;
            control_open = 0;
        }
        return 1;
    }
    if (menu_open >= 0) {
        menu_open = -1;
        menu_selected = -1;
    }
    if (control_open) {
        int x, y, w, h;
        control_geometry(&x, &y, &w, &h);
        if (hit(x, y, w, h)) {
            int bw = (w - 44) / 2;
            if (my >= y + 156 && my < y + 190) {
                if (mx < x + 16 + bw) calendar_open();
                else clockwin_open();
                control_open = 0;
            } else if (my >= y + 198 && my < y + 232) {
                setwin_open();
                control_open = 0;
            }
            return 1;
        }
        control_open = 0;
        return 0;
    }
    return 0;
}

static void desktop_click(void) {
    serial_puts("[GUI-TEST] xy=");
    gui_trace_hex16(mx); serial_puts(","); gui_trace_hex16(my); serial_puts("\n");
    if (launchpad_open) { launchpad_click(); return; }
    if (ctx_open) {
        if (!hit(ctx_x, ctx_y, CTX_W, ctx_h())) { ctx_open = 0; return; }
        int idx = (my - ctx_y - CTX_PAD) / CTX_ROW;
        if (idx < 0) idx = 0;
        if (idx >= ctx_cnt) idx = ctx_cnt - 1;
        ctx_open = 0;
        if (ctx_type == 0) {
            if (idx == 0) notepad_open();
            else if (idx == 1) trashwin_open();
            else if (idx == 2) setwin_open();
            else if (idx == 3) aboutwin_open();
            else if (idx == 4) { scan_desktop_files(); wall_valid = 0; }
        } else if (ctx_type == 1) {
            if (idx == 0) notepad_open_file(ctx_file);
            else if (idx == 1) { trash_move_file(ctx_file); scan_desktop_files(); }
        } else if (ctx_type == 2) {
            int app = ctx_app, win = ctx_window;
            if (idx == 0) {
                if (win >= 0 && wm_is_open(win)) {
                    if (wm_is_minimized(win)) wm_restore(win);
                    else if (win == wm_focused()) wm_minimize(win);
                    else wm_focus(win);
                } else if (app >= 0) launch_app(app);
            } else if (idx == 1 && app >= 0) {
                pinned_apps ^= 1u << app;
                if (settings_save() == FS_OK)
                    gui_notify((pinned_apps & (1u << app)) ? "Pinned" : "Unpinned");
            } else if (idx == 2 && win >= 0 && wm_is_open(win)) wm_close(win);
        }
        return;
    }
    if (handle_menu_click()) return;
    if (menu_open >= 0) { menu_open = -1; return; }
    if (start_open) {
        struct sm_layout l;
        sm_layout_get(&l);
        int sy = sm_y();
        if (!hit(l.x, sy, l.w, l.h)) { start_open = 0; return; }
        {
            int bx, by, bw, bh;
            sm_toggle_rect(&l, &bx, &by, &bw, &bh);
            if (hit(bx, by + sy - l.y, bw, bh)) { sm_toggle_view(); return; }
        }
        for (int i = 0; i < sm_visible_count(); i++) {
            int tx, ty;
            sm_tile_rect(&l, i, &tx, &ty);
            ty += sy - l.y;
            if (hit(tx, ty, l.tile_w, l.tile_h)) {
                start_open = 0; launch_app(sm_visible_app(i)); return;
            }
        }
        for (int i = 0; i < 4; i++) {
            int px, py;
            sm_power_rect(&l, i, &px, &py);
            py += sy - l.y;
            if (hit(px, py, l.power_w, l.power_h)) {
                start_open = 0;
                if (i == 0) do_logout();
                else if (i == 1) do_reboot();
                else if (i == 2) do_shutdown();
                else if (i == 3) do_panic();
                return;
            }
        }
        return;
    }
    if (dock_contains(mx, my, SW, SH, mb_h(), wm_effective_dock_edge())) {
        struct task_geom g; task_geom_get(&g);
        if (hit(g.start_x, g.start_y, g.start_w, g.start_h)) {
            if (wm_style() == WM_STYLE_MACOS) { launchpad_toggle(); return; }
            serial_puts("[GUI-TEST] start-hit\n");
            start_open = !start_open;
            if (start_open) start_anim_at = pit_ticks(), start_all = 0;
            return;
        }
        int app = app_at_taskbar(mx, my, &g);
        if (app >= 0) {
            int win = app_window(app);
            if (win < 0) launch_app(app);
            else if (wm_is_minimized(win)) wm_restore(win);
            else if (win == wm_focused()) wm_minimize(win);
            else wm_focus(win);
            return;
        }
        int slot = 0, bx, by, bw, bh;
        for (int i = 0; i < WM_MAX; i++) {
            if (!wm_is_open(i) || pinned_window(i)) continue;
            if (!task_window_rect(&g, slot, &bx, &by, &bw, &bh)) break;
            if (hit(bx, by, bw, bh)) {
                if (wm_is_minimized(i)) wm_restore(i);
                else if (i == wm_focused()) wm_minimize(i);
                else wm_focus(i);
                return;
            }
            slot++;
        }
        return;
    }
    if (wm_hit_test(mx, my)) { wm_click(mx, my, 1); return; }
    for (int i = 0; i < df_cnt; i++) {
        int x, y; desk_file_rect(i, &x, &y);
        if (hit(x, y, 100, 82)) {
            if (name_is_ppm(df_names[i])) photos_open();
            else notepad_open_file(df_names[i]);
            return;
        }
    }
}

static void desktop_rclick(void) {
    if (launchpad_open) { launchpad_open = 0; return; }
    if (ctx_open) { ctx_open = 0; return; }
    if (menu_open >= 0 || control_open) { menu_open = -1; control_open = 0; return; }
    if (my < mb_h()) return;
    if (start_open) {
        struct sm_layout l; sm_layout_get(&l);
        int sy = sm_y();
        for (int i = 0; i < sm_visible_count(); i++) {
            int tx, ty; sm_tile_rect(&l, i, &tx, &ty);
            ty += sy - l.y;
            if (hit(tx, ty, l.tile_w, l.tile_h)) { open_context_app(sm_visible_app(i)); return; }
        }
        start_open = 0;
        return;
    }
    if (wm_hit_test(mx, my)) return;
    if (dock_contains(mx, my, SW, SH, mb_h(), wm_effective_dock_edge())) {
        struct task_geom g; task_geom_get(&g);
        int app = app_at_taskbar(mx, my, &g);
        if (app >= 0) { open_context_app(app); return; }
        int slot = 0, bx, by, bw, bh;
        for (int i = 0; i < WM_MAX; i++) {
            if (!wm_is_open(i) || pinned_window(i)) continue;
            if (!task_window_rect(&g, slot, &bx, &by, &bw, &bh)) break;
            if (hit(bx, by, bw, bh)) {
                int app_id = app_for_window(i);
                if (app_id >= 0) open_context_app(app_id);
                return;
            }
            slot++;
        }
        return;
    }
    for (int i = 0; i < df_cnt; i++) {
        int x, y; desk_file_rect(i, &x, &y);
        if (hit(x, y, 100, 82)) { open_context_file(df_names[i]); return; }
    }
    open_context_desktop();
}

static void login_key(int k) {
    if (k == '\n') { attempt_login(); return; }
    if (k == '\t') {
        int nu = user_count();
        if (nu > 0) sel_user = (sel_user + 1) % nu;
        user_set_current(user_name_at(sel_user));
        pcap = 0; pin[0] = 0; login_err[0] = 0;
        return;
    }
    if (k == 27) { pcap = 0; pin[0] = 0; login_err[0] = 0; return; }
    if (login_err[0] && (k == '\b' || (k >= 32 && k < 127))) login_err[0] = 0;
    if (k >= 32 && k < 127 && pcap < 31) { pin[pcap++] = (char)k; pin[pcap] = 0; }
    if (k == '\b' && pcap) { pin[--pcap] = 0; }
}

static void desktop_key(int k) {
    if (k == KEY_ALT_TAB) {
        start_open = 0; ctx_open = 0; menu_open = -1;
        menu_selected = -1; control_open = 0; launchpad_open = 0;
        int focused = wm_focused();
        for (int step = 1; step <= WM_MAX; step++) {
            int id = (focused + step + WM_MAX) % WM_MAX;
            if (wm_is_open(id)) {
                wm_restore(id);
                wm_focus(id);
                return;
            }
        }
        return;
    }
    if (k == KEY_START || (k == KEY_F4 && wm_style() == WM_STYLE_MACOS)) {
        ctx_open = 0; menu_open = -1; menu_selected = -1; control_open = 0;
        if (wm_style() == WM_STYLE_MACOS) {
            start_open = 0;
            launchpad_toggle();
            return;
        }
        launchpad_open = 0;
        start_open = !start_open;
        if (start_open) {
            start_anim_at = pit_ticks(), start_all = 0;
            start_selected_app = 0; start_selected_power = 0; start_power_focus = 0;
        }
        return;
    }
    if (launchpad_open) {
        if (launchpad_key(k)) return;
    }
    if (k == KEY_F10) {
        ctx_open = 0; control_open = 0;
        if (mb_h() <= 0) {
            if (wm_style() == WM_STYLE_WIN10) {
                start_open = !start_open;
                if (start_open) {
                    start_anim_at = pit_ticks(), start_all = 0;
                    start_selected_app = 0; start_selected_power = 0; start_power_focus = 0;
                }
            }
            return;
        }
        start_open = 0;
        if (menu_open >= 0) {
            menu_open = -1;
            menu_selected = -1;
        } else {
            menu_open = 0;
            menu_selected = 0;
        }
        return;
    }
    if (k == 27) {
        if (ctx_open) { ctx_open = 0; return; }
        if (start_open) { start_open = 0; return; }
        if (menu_open >= 0) { menu_open = -1; menu_selected = -1; return; }
        if (control_open) { control_open = 0; return; }
    }
    if (menu_open >= 0) {
        int count = menu_item_count(menu_open);
        if (k == KEY_DOWN || k == KEY_RIGHT) {
            if (k == KEY_RIGHT) {
                menu_open = (menu_open + 1) % MENU_COUNT;
                count = menu_item_count(menu_open);
                menu_selected = 0;
            } else {
                menu_selected = menu_selected < 0 ? 0 : (menu_selected + 1) % count;
            }
            return;
        }
        if (k == KEY_UP) {
            menu_selected = menu_selected <= 0 ? count - 1 : menu_selected - 1;
            return;
        }
        if (k == KEY_LEFT) {
            menu_open = (menu_open + MENU_COUNT - 1) % MENU_COUNT;
            count = menu_item_count(menu_open);
            menu_selected = count > 0 ? 0 : -1;
            return;
        }
        if (k == KEY_HOME) { menu_selected = 0; return; }
        if (k == KEY_END) { menu_selected = count - 1; return; }
        if (k == '\n' && menu_selected >= 0 && menu_selected < count) {
            run_global_menu_action(menu_open, menu_selected);
            return;
        }
        return;
    }
    if (start_open) {
        if (k == 'a' || k == 'A') { sm_toggle_view(); return; }
        if (start_selected_app >= sm_visible_count()) start_selected_app = 0;
        if (k == '\t') {
            start_power_focus = !start_power_focus;
            return;
        }
        if (k == KEY_UP || k == KEY_DOWN || k == KEY_LEFT || k == KEY_RIGHT) {
            if (start_power_focus) {
                if (k == KEY_LEFT && (start_selected_power & 1)) start_selected_power--;
                else if (k == KEY_RIGHT && !(start_selected_power & 1)) start_selected_power++;
                else if (k == KEY_UP && start_selected_power >= 2) start_selected_power -= 2;
                else if (k == KEY_DOWN && start_selected_power < 2) start_selected_power += 2;
            } else {
                int index = start_selected_app, col = index % 3;
                if (k == KEY_LEFT && col > 0) start_selected_app--;
                else if (k == KEY_RIGHT && col < 2 && index + 1 < sm_visible_count()) start_selected_app++;
                else if (k == KEY_UP && index >= 3) start_selected_app -= 3;
                else if (k == KEY_DOWN && index + 3 < sm_visible_count()) start_selected_app += 3;
            }
            return;
        }
        if (k == KEY_HOME) {
            if (start_power_focus) start_selected_power = 0;
            else start_selected_app = 0;
            return;
        }
        if (k == KEY_END) {
            if (start_power_focus) start_selected_power = 3;
            else start_selected_app = sm_visible_count() ? sm_visible_count() - 1 : 0;
            return;
        }
        if (k == '\n') {
            if (start_power_focus) {
                start_open = 0;
                if (start_selected_power == 0) do_logout();
                else if (start_selected_power == 1) do_reboot();
                else if (start_selected_power == 2) do_shutdown();
                else do_panic();
            } else {
                int app = sm_visible_app(start_selected_app);
                if (app >= 0) { start_open = 0; launch_app(app); }
            }
            return;
        }
        return;
    }
    if (!ctx_open) wm_key(k);
}

static int desktop_overlay_open(void) {
    return start_open || ctx_open || launchpad_open || control_open || menu_open >= 0;
}

void gui_main(void) {
    uint64_t w, h; console_pixels(&w, &h);
    SW = (int)w; SH = (int)h;
    console_backbuffer();
    wall_cache_init();
    mouse_init();
    users_init();
    caspian_app_registry_init();
    wm_set_theme(0x0E1626, 0x16223A, 0xE8F0FA, 0x3DA5F4);
    settings_load();
    if (caspian_app_rejected_count())
        gui_notify("Some native apps were rejected");
    state = 0; sel_user = 0; pcap = 0; pin[0] = 0; login_err[0] = 0;
    if (user_count() > 0) user_set_current(user_name_at(sel_user));
    start_open = 0; ctx_open = 0; menu_open = -1; control_open = 0;
    start_selected_app = 0; start_selected_power = 0; start_power_focus = 0;
    menu_selected = -1;

    int last_mx = -9999, last_my = -9999, last_ml = 0, last_mr = 0;
    int last_sec = -1, last_minute = -1, last_blink = -1, last_tq = -1;
    int last_hover_redraw = 0;
    int need_redraw = 1;

    for (;;) {
        int dirty = 0, content_dirty = 0;
        int top_dirty = 0, bottom_dirty = 0, refresh_id = -1;

        int had_key = 0, overlay_before_key = desktop_overlay_open();
        uint32_t gen_before_key = wm_generation();
        for (;;) {
            int k = kb_getkey();
            if (k < 0) break;
            had_key = 1;
            if (state == 0) login_key(k);
            else desktop_key(k);
        }
        if (had_key) {
            /* If the key only edited the focused window's content, repaint and
             * present that window rectangle instead of the whole desktop. */
            if (state == 1 && !overlay_before_key && !desktop_overlay_open() &&
                wm_generation() == gen_before_key && wm_focused() >= 0) {
                refresh_id = wm_focused();
                dirty = 1;
            } else {
                dirty = 1; content_dirty = 1;
            }
        }

        mouse_poll(&mx, &my, &ml, &mr);
        mouse_clamp(SW, SH);
        int pointer_moved = mx != last_mx || my != last_my;
        if (pointer_moved || ml != last_ml || mr != last_mr) dirty = 1;
        if (ml != last_ml || mr != last_mr) content_dirty = 1;
        ui_set_mouse(mx, my);

        /* drain latched button presses (uses the position at press time) */
        {
            int cx, cy, cb;
            while (mouse_pop_click(&cx, &cy, &cb)) {
                int partial_click = 0, foc0 = -1;
                uint32_t g0 = wm_generation();
                if (state == 1 && cb == 1 && !desktop_overlay_open()) {
                    foc0 = wm_focused();
                    if (foc0 >= 0 && wm_hit_id(cx, cy) == foc0) {
                        int wx, wy, ww, wh;
                        if (wm_rect(foc0, &wx, &wy, &ww, &wh) && cy >= wy + WM_TITLE_H)
                            partial_click = 1;
                    }
                }
                dirty = content_dirty = 1;
                int amx = mx, amy = my;
                mx = cx; my = cy;
                ui_set_mouse(mx, my);
                if (state == 0) { serial_puts("[GUI-TEST] login-click\n"); if (cb == 1) login_click(); }
                else if (cb == 1) { serial_puts("[GUI-TEST] desktop-click\n"); desktop_click(); }
                else if (cb == 2) desktop_rclick();
                mx = amx; my = amy;
                ui_set_mouse(mx, my);
                if (partial_click && !desktop_overlay_open() &&
                    wm_generation() == g0 && wm_focused() == foc0) {
                    dirty = 1; content_dirty = 0;
                    refresh_id = foc0;
                }
            }
        }

        {
            int wd = mouse_wheel_get();
            if (wd && state == 1 && !start_open && !ctx_open) {
                dirty = content_dirty = 1;   /* redraw right away */
                int wid = wm_hit_id(mx, my);
                if (wid >= 0) office_scroll(wid, wd);
                if (wid >= 0 && wid == termwin_id()) termwin_scroll(wd);
                else if (wid >= 0 && wid == fmwin_id()) fmwin_scroll(wd);
                else if (wid >= 0 && wid == notepad_id()) notepad_scroll(wd);
                else if (wid >= 0 && wid == trashwin_id()) trashwin_scroll(wd);
                else if (wid >= 0 && wid == photos_id()) photos_scroll(wd);
                else if (wid >= 0 && wid == packages_id()) packages_scroll(wd);
                else if (wid >= 0 && wid == helpwin_id()) helpwin_scroll(wd);
                else if (wid >= 0 && wid == storagewin_id()) storagewin_scroll(wd);
            }
        }

        blink_on = caret_blink();
        char clk[9]; console_read_clock(clk);
        int sec = (clk[6] - '0') * 10 + (clk[7] - '0');
        int minute = (clk[0] - '0') * 10 + (clk[1] - '0');
        minute = minute * 60 + (clk[3] - '0') * 10 + (clk[4] - '0');
        if (minute != last_minute) {
            dirty = 1;
            if (state == 1) {
                if (start_open || ctx_open || control_open || menu_open >= 0 || launchpad_open)
                    content_dirty = 1;
                else
                    top_dirty = bottom_dirty = 1;
            } else content_dirty = 1;
        }
        if (sec != last_sec && state == 1) {
            int focused = wm_focused();
            if (focused >= 0 && wm_icon(focused) == UI_ICON_CLOCK) {
                refresh_id = focused;
                dirty = 1;
            }
        }
        if (blink_on != last_blink) {
            if (state == 0) dirty = content_dirty = 1;
            else if (launchpad_open) dirty = content_dirty = 1;
            else if (wm_focused() >= 0) { refresh_id = wm_focused(); dirty = 1; }
        }

        {
            int tq = (int)(pit_ticks() / 4);
            if (tq != last_tq) {
                if (state == 1 && !launchpad_open && wm_tick()) {
                    int focused = wm_focused();
                    if (focused >= 0 && wm_icon(focused) == UI_ICON_SNAKE) {
                        refresh_id = focused;
                        dirty = 1;
                    }
                }
                last_tq = tq;
            }
        }
        if (state == 1 && start_open && pit_ticks() - start_anim_at < 12)
            dirty = content_dirty = 1;

        if (notification_pending) {
            notification_pending = 0;
            dirty = content_dirty = 1;
        }
        if (notification_shown && pit_ticks() >= notification_until) {
            notification_shown = 0;
            dirty = content_dirty = 1;
        }

        if (state == 1 && ml && !ctx_open && !start_open && !launchpad_open) {
            wm_drag_to(mx, my);
            if (pointer_moved) {
                /* Only a window drag changes the whole scene. Holding the
                 * button inside an app just repaints that window. */
                if (wm_dragging()) content_dirty = 1;
                else if (wm_focused() >= 0) { refresh_id = wm_focused(); dirty = 1; }
            }
        }
        else wm_drag_end();

        if (state == 1 && pointer_moved && !content_dirty) {
            if (launchpad_open) {
                if (lp_cell_at(mx, my) != lp_cell_at(last_mx, last_my)) {
                    dirty = content_dirty = 1;
                }
            } else if (start_open || ctx_open || control_open || menu_open >= 0) {
                dirty = content_dirty = 1;
            } else {
                int octl = wm_control_hover_key(last_mx, last_my);
                int nctl = wm_control_hover_key(mx, my);
                if (octl != nctl) content_dirty = 1;
                if (!content_dirty) {
                    int owin = win_body_at(last_mx, last_my);
                    int nwin = win_body_at(mx, my);
                    if (owin >= 0 || nwin >= 0) {
                        if (owin != nwin) content_dirty = 1;
                        else if (nwin >= 0) {
                            /* Hover states inside an app repaint at a capped rate so
                             * pointer/cursor motion stays fluid between redraws. */
                            int nowt = (int)pit_ticks();
                            if (nowt - last_hover_redraw >= 8) {
                                last_hover_redraw = nowt;
                                if ((refresh_id < 0 || refresh_id == nwin) && nwin == wm_focused()) {
                                    refresh_id = nwin;
                                    dirty = 1;
                                } else {
                                    content_dirty = 1;
                                }
                            }
                        }
                    } else if (desk_file_at(mx, my) != desk_file_at(last_mx, last_my)) {
                        content_dirty = 1;
                    }
                }
                if (!content_dirty) {
                    if (top_hover_key(mx, my) != top_hover_key(last_mx, last_my)) top_dirty = 1;
                    if (dock_hover_key(mx, my) != dock_hover_key(last_mx, last_my)) bottom_dirty = 1;
                    if (top_dirty || bottom_dirty) dirty = 1;
                }
            }
            if (content_dirty) dirty = 1;
        }

        if (need_redraw || dirty) {
            int full_redraw = need_redraw || content_dirty;
            if (state == 1 && (start_open || ctx_open || control_open || menu_open >= 0 || launchpad_open)) {
                if (refresh_id >= 0) full_redraw = 1;
            }
            if (full_redraw) {
                if (state == 0) draw_login();
                else draw_desktop();
                console_present_all();
            } else {
                console_rect_t regions[8];
                int region_count = 0;
                int oldcx, oldcy;
                if (ui_cursor_saved(&oldcx, &oldcy)) {
                    ui_cursor_restore();
                    regions[region_count++] = (console_rect_t){ oldcx, oldcy, 13, 20 };
                }
                if (refresh_id >= 0 && wm_draw_content(refresh_id)) {
                    int wx, wy, ww, wh;
                    wm_rect(refresh_id, &wx, &wy, &ww, &wh);
                    console_rect_t content = {
                        wx + 1, wy + WM_TITLE_H, ww - 2, wh - WM_TITLE_H - 1
                    };
                    if (region_count < 8) regions[region_count++] = content;
                    else console_present(content.x, content.y, content.w, content.h);
                }
                if ((top_dirty || bottom_dirty) &&
                    !redraw_desktop_chrome(top_dirty, bottom_dirty, regions, &region_count)) {
                    draw_desktop();
                    console_present_all();
                    region_count = 0;
                } else {
                    ui_draw_cursor(mx, my);
                    if (region_count < 8)
                        regions[region_count++] = (console_rect_t){ mx, my, 13, 20 };
                    else
                        console_present(mx, my, 13, 20);
                    if (region_count > 0) console_present_batch(regions, region_count);
                }
            }
            need_redraw = 0;
            last_mx = mx; last_my = my; last_ml = ml; last_mr = mr;
            last_sec = sec; last_minute = minute; last_blink = blink_on;
        }
        __asm__ volatile("hlt");
    }
}
