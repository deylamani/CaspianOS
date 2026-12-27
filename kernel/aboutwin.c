#include <stdint.h>
#include "aboutwin.h"
#include "ui.h"
#include "wm.h"
#include "console.h"

static int abt_id = -1;

static void spec_card(int x, int y, int w, int h, const char *label, const char *value) {
    const ui_theme_t *t = ui_theme();
    ui_card(x, y, w, h, 11);
    ui_text(x + 12, y + 10, label, t->accent_hi, 1);
    ui_text_fit(x + 12, y + 28, w - 24, value, t->text, 1);
}

static void abt_draw(int id, int x, int y, int w, int h) {
    (void)id;
    const ui_theme_t *t = ui_theme();

    /* hero banner */
    int hx = x + 16, hy = y + 16, hw = w - 32, hh = 108;
    uint32_t htop = ui_mix(t->content, t->accent, t->dark ? 70 : 54);
    uint32_t hbot = ui_mix(t->content, t->accent, t->dark ? 26 : 22);
    console_round_grad(hx, hy, hw, hh, 14, htop, hbot);
    console_round_border(hx, hy, hw, hh, 14, 1, t->accent, 110);
    console_circle_alpha(hx + 58, hy + 54, 46, 0xFFFFFF, 16);
    ui_logo(hx + 58, hy + 54, 30);
    ui_text(hx + 112, hy + 20, "CaspianOS", t->text, 4);
    /* version chip */
    int vx = hx + 112 + ui_text_w("CaspianOS", 4) + 12;
    console_round(vx, hy + 30, 62, 26, 8, t->accent);
    ui_text_c(vx + 31, hy + 36, "0.5", t->on_accent, 2);
    ui_text(hx + 114, hy + 62, "A 64-bit desktop built from scratch", t->text_dim, 1);
    ui_text(hx + 114, hy + 80, "x86_64  |  Limine  |  freestanding C", t->text_mute, 1);

    /* spec cards */
    int gy = y + 140;
    int cw = (w - 32 - 12) / 2;
    spec_card(x + 16, gy, cw, 56, "KERNEL", "Caspian Kernel (x86_64)");
    spec_card(x + 16 + cw + 12, gy, cw, 56, "DESKTOP", "Caspian Desktop + WM");
    spec_card(x + 16, gy + 66, cw, 56, "SHELL & FILESYSTEM", "caspian-sh + CaspianFS");
    spec_card(x + 16 + cw + 12, gy + 66, cw, 56, "PACKAGES", "cpk-get package manager");

    /* tips card */
    int ty = gy + 136;
    int th = y + h - ty - 16;
    if (th < 80) th = 80;
    ui_card(x + 16, ty, w - 32, th, 12);
    ui_text(x + 30, ty + 14, "TIPS & SHORTCUTS", t->accent_hi, 1);
    static const char *const tips[] = {
        "Start menu = applications + power actions",
        "Terminal: help, ls, colors, theme 0-3, clear",
        "Windows: drag the title bar, double-click to maximize",
        "Settings: dark/light, six accents, wallpapers, hex gradient",
    };
    for (int i = 0; i < 4; i++) {
        int ly = ty + 34 + i * 19;
        console_circle(x + 34, ly + 4, 2, t->accent);
        ui_text(x + 44, ly, tips[i], t->text_dim, 1);
    }
    ui_text(x + 30, ty + th - 18, "CaspianOS v1  |  built from scratch", t->text_mute, 1);
}

static void abt_click(int id, int lx, int ly) { (void)id; (void)lx; (void)ly; }
static void abt_key(int id, int k) { (void)id; (void)k; }

int aboutwin_open(void) {
    if (abt_id >= 0 && wm_is_open_as(abt_id, "About CaspianOS")) { wm_focus(abt_id); return abt_id; }
    abt_id = -1;
    abt_id = wm_open("About CaspianOS", 130, 46, 540, 470, abt_draw, abt_key, abt_click);
    wm_set_icon(abt_id, UI_ICON_ABOUT);
    return abt_id;
}
