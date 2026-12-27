#include <stdint.h>
#include "installer.h"
#include "ui.h"
#include "console.h"
#include "mouse.h"
#include "keyboard.h"
#include "ata.h"
#include "fs.h"
#include "users.h"
#include "install_storage.h"
#include "pit.h"
#include "kstring.h"
#include "setwin.h"
#include "wm.h"

#define INS_W 560
#define INS_H 440
#define INS_HEADER 76
#define CU_THUMB_W 64
#define CU_THUMB_H 30
#define CU_THUMB_GAP 8
#define CU_CELL_H 44

enum {
    ST_CONFIRM = 0, ST_PROGRESS, ST_ROOT_PW, ST_ROOT_PW2,
    ST_USER_NAME, ST_USER_PW, ST_USER_PW2, ST_CUSTOMIZE, ST_DONE
};

static int istate, ierr;
static char inbuf[40];
static int inlen;
static char pw_a[40];
static char uname_pending[16];
static char ierr_msg[72];
static int done_user;
static char done_uname[16];
static int install_failed;
static int root_pw_set;
static int cu_style, cu_dark = 1, cu_accent, cu_wall, cu_saved;
static const uint32_t cu_accents[6] = {
    0x3DA5F4, 0x2DD4BF, 0x4CD97B, 0x8B7CF6, 0xF472B6, 0xF5B93D
};
static int fx, fy;

static void set_err(const char *m) {
    int i = 0;
    if (!m) { ierr = 0; ierr_msg[0] = 0; return; }
    while (m[i] && i < 71) { ierr_msg[i] = m[i]; i++; }
    ierr_msg[i] = 0;
    ierr = 1;
}
static void str_copy(char *dst, const char *src, int max) {
    int i = 0;
    while (src[i] && i < max - 1) { dst[i] = src[i]; i++; }
    dst[i] = 0;
}
static void clear_input(void) { inbuf[0] = 0; inlen = 0; set_err(0); }
static void set_install_error(int rc) {
    char msg[72];
    const char *prefix = "Install failed: ";
    const char *detail = fs_strerror(rc);
    int i = 0;
    while (prefix[i] && i < 71) { msg[i] = prefix[i]; i++; }
    int j = 0;
    while (detail[j] && i < 71) msg[i++] = detail[j++];
    msg[i] = 0;
    install_failed = 1;
    istate = ST_ROOT_PW;
    clear_input();
    set_err(msg);
}

static int has_input(void) { return istate >= ST_ROOT_PW && istate <= ST_USER_PW2; }
static int input_hidden(void) { return istate != ST_USER_NAME; }
static int spin(void) { return (int)((pit_ticks() / 50) & 1); }

static void draw_button(int x, int y, int w, int h, const char *label, int style, int mx, int my) {
    int hov = mx >= x && mx < x + w && my >= y && my < y + h;
    ui_button(x, y, w, h, label, style, hov);
}

static void ins_geom(int *bx1, int *by1, int *bx2, int *by2) {
    int bw = 160, bh = 40;
    *bx1 = fx + INS_W - 26 - bw;
    *by1 = fy + INS_H - 26 - bh;
    *bx2 = *bx1 - 10 - bw;
    *by2 = *by1;
}

static void draw_field(int x, int y, int w, int h, int mx, int my, const char *placeholder) {
    const ui_theme_t *t = ui_theme();
    int hov = mx >= x && mx < x + w && my >= y && my < y + h;
    ui_inset(x, y, w, h, 10, 1);
    if (hov) console_round_border(x, y, w, h, 10, 1, t->border2, 180);
    if (inlen == 0) {
        ui_text(x + 14, y + 15, placeholder, t->text_mute, 1);
        if (spin()) console_round(x + 14, y + 9, 2, 16, 1, t->accent);
    } else if (input_hidden()) {
        int n = inlen > 22 ? 22 : inlen;
        for (int i = 0; i < n; i++) console_circle(x + 20 + i * 12, y + h / 2, 3, t->text);
        if (spin()) console_round(x + 20 + n * 12, y + 9, 2, 16, 1, t->accent);
    } else {
        ui_text_fit(x + 14, y + 14, w - 34, inbuf, t->text, 2);
        if (spin()) {
            int tw = ui_text_w(inbuf, 2);
            if (tw > w - 36) tw = w - 36;
            console_round(x + 14 + tw + 1, y + 10, 2, 16, 1, t->accent);
        }
    }
}

static void ins_draw(int W, int H, int mx, int my) {
    const ui_theme_t *t = ui_theme();
    console_reset_clip();
    ui_wallpaper(console_draw_surface(), W, H, console_stride(), 0, 2, 0x1A2A4A, 0x3A5A8A);
    console_rect_alpha(0, 0, W, H, 0x040A14, 165);

    fx = (W - INS_W) / 2;
    fy = (H - INS_H) / 2;
    if (fy < 12) fy = 12;

    console_shadow(fx, fy, INS_W, INS_H, 18, 10, 26, 160);
    console_round(fx, fy, INS_W, INS_H, 18, t->surface);
    console_round_border(fx, fy, INS_W, INS_H, 18, 1, t->border2, 255);

    /* header with rounded top only */
    uint32_t htop = ui_mix(t->accent, 0xFFFFFF, 34);
    uint32_t hbot = ui_mix(t->accent, 0x0A1424, 36);
    console_round_grad(fx, fy, INS_W, INS_HEADER, 18, htop, hbot);
    console_rect(fx, fy + INS_HEADER - 20, INS_W, 20, hbot);
    console_rect_alpha(fx + 22, fy + 1, INS_W - 44, 1, 0xFFFFFF, 90);

    int light_head = ui_lum(htop) > 168;
    uint32_t hfg = light_head ? 0x10203A : 0xFFFFFF;
    uint32_t hfg_dim = light_head ? 0x25395A : 0xD8E8FF;
    ui_logo(fx + 44, fy + 38, 20);
    ui_text(fx + 78, fy + 17, "CaspianOS Setup", hfg, 3);
    ui_text(fx + 80, fy + 50, "CaspianFS data volume; boot from live ISO", hfg_dim, 1);

    int cx = fx + 30, cy = fy + INS_HEADER + 22;
    int cw = INS_W - 60;
    int b1x, b1y, b2x, b2y;
    ins_geom(&b1x, &b1y, &b2x, &b2y);

    /* progress dots */
    {
        int step = 0;
        if (istate == ST_CONFIRM || istate == ST_PROGRESS) step = 0;
        else if (istate == ST_ROOT_PW || istate == ST_ROOT_PW2) step = 1;
        else if (istate >= ST_USER_NAME && istate <= ST_USER_PW2) step = 2;
        else if (istate == ST_CUSTOMIZE) step = 3;
        else step = 4;
        for (int i = 0; i < 5; i++) {
            int dx = fx + 30 + i * 16, dy = fy + INS_H - 26;
            console_circle(dx, dy, i <= step && istate != ST_CONFIRM ? 4 : 3, i <= step && istate != ST_CONFIRM ? t->accent : t->surface3);
        }
    }

    if (istate == ST_CONFIRM) {
        int no_disk = (ata_sector_count() == 0);
        ui_icon(UI_ICON_INSTALL, cx, cy, 44);
        ui_text(cx + 58, cy + 2, "Ready to install", t->text, 3);
        ui_text(cx + 60, cy + 32, "Initializes CaspianFS data; live ISO required to boot.", t->text_dim, 1);

        int sy = cy + 62;
        ui_card(cx, sy, cw, 94, 12);
        ui_text(cx + 16, sy + 13, "TARGET DISK", t->text_mute, 1);
        if (no_disk) {
            ui_text(cx + 16, sy + 36, "No disk detected", t->danger_text, 2);
            ui_text(cx + 16, sy + 64, "Attach a disk to the VM or machine, then reopen Setup.", t->text_mute, 1);
        } else {
            char line[72]; int p = 0;
            const char *m = ata_model();
            while (*m && p < 34) line[p++] = *m++;
            const char *pre = "   ";
            for (int i = 0; pre[i]; i++) line[p++] = pre[i];
            uint64_t mb = (uint64_t)ata_sector_count() / 2048;
            char tmp[24]; int tn = 0;
            if (mb == 0) tmp[tn++] = '0';
            while (mb) { tmp[tn++] = (char)('0' + (int)(mb % 10)); mb /= 10; }
            while (tn) line[p++] = tmp[--tn];
            const char *suf = " MiB total"; while (*suf) line[p++] = *suf++;
            line[p] = 0;
            ui_text_fit(cx + 16, sy + 36, cw - 32, line, t->text, 2);
            ui_text(cx + 16, sy + 64, "All data on this disk will be permanently erased.", t->danger_text, 1);
        }

        int wy = sy + 108;
        console_round(cx, wy, cw, 50, 12, t->warn_soft);
        console_round_border(cx, wy, cw, 50, 12, 1, t->warn, 120);
        ui_text(cx + 14, wy + 9, "WARNING", t->warn, 1);
        ui_text(cx + 14, wy + 25, "Creates a new CaspianFS volume and seeds system files.", t->text_dim, 1);

        if (no_disk) {
            draw_button(b1x, b1y, 160, 40, "Close", UI_BTN_NORMAL, mx, my);
        } else {
            draw_button(b2x, b2y, 160, 40, "Cancel", UI_BTN_NORMAL, mx, my);
            draw_button(b1x, b1y, 160, 40, "Erase & Install", UI_BTN_DANGER, mx, my);
        }
    } else if (istate == ST_PROGRESS) {
        ui_icon(UI_ICON_INSTALL, cx, cy, 44);
        ui_text(cx + 58, cy + 2, "Installing", t->text, 3);
        ui_text(cx + 60, cy + 32, "Please wait while the disk is prepared...", t->text_dim, 1);
        int sy = cy + 78;
        static const char *const steps[3] = {
            "Formatting CaspianFS volume", "Seeding default system files", "Preparing user accounts"
        };
        for (int i = 0; i < 3; i++) {
            int ry = sy + i * 42;
            ui_card(cx, ry, cw, 34, 9);
            if (i == 0) console_ring(cx + 22, ry + 17, 7, 2, t->accent);
            else console_circle(cx + 22, ry + 17, 4, t->surface3);
            ui_text(cx + 40, ry + 13, steps[i], i == 0 ? t->text : t->text_mute, 1);
        }
    } else if (has_input()) {
        const char *title = "";
        const char *sub = "";
        const char *ph = "";
        const char *btn1 = "Continue";
        int show_skip = 0;
        if (istate == ST_ROOT_PW) {
            title = "Root password";
            sub = "Choose a password for the root account. Required to sign in.";
            ph = "Enter a password";
        } else if (istate == ST_ROOT_PW2) {
            title = "Confirm password";
            sub = "Type the root password again to make sure it matches.";
            ph = "Repeat root password";
        } else if (istate == ST_USER_NAME) {
            title = "Personal account";
            sub = "Optionally create a user account. Leave blank to skip.";
            ph = "Username (optional)";
            btn1 = "Create Account"; show_skip = 1;
        } else if (istate == ST_USER_PW) {
            title = "User password";
            sub = "Choose a password for the new personal account.";
            ph = "Enter user password";
        } else {
            title = "Repeat user password";
            sub = "Type the user password again to confirm.";
            ph = "Repeat user password";
        }
        ui_text(cx, cy + 2, title, t->text, 3);
        ui_text_fit(cx, cy + 36, cw, sub, t->text_dim, 1);
        int fy0 = cy + 74;
        ui_text(cx, fy0 - 16, (istate == ST_USER_NAME) ? "USERNAME" : "PASSWORD", t->text_mute, 1);
        draw_field(cx, fy0, cw, 40, mx, my, ph);
        if (istate == ST_USER_NAME)
            ui_text(cx, fy0 + 48, "1-15 characters: letters, digits, dashes or underscores.", t->text_mute, 1);
        else
            ui_text(cx, fy0 + 48, "Passwords can contain any printable characters.", t->text_mute, 1);
        if (ierr) {
            console_round(cx, fy0 + 70, cw, 30, 9, t->danger_soft);
            console_round_border(cx, fy0 + 70, cw, 30, 9, 1, t->danger, 110);
            ui_text_fit(cx + 12, fy0 + 81, cw - 24, ierr_msg, t->danger_text, 1);
        }
        draw_button(b1x, b1y, 160, 40, btn1, UI_BTN_PRIMARY, mx, my);
        if (show_skip) draw_button(b2x, b2y, 160, 40, "Skip", UI_BTN_NORMAL, mx, my);
    } else if (istate == ST_CUSTOMIZE) {
        ui_text(cx, cy + 2, "Personalize your desktop", t->text, 3);
        ui_text_fit(cx, cy + 30, cw, "Pick how CaspianOS looks. You can change all of this later in Settings.", t->text_dim, 1);
        static const char *const stl[3] = { "Caspian", "macOS", "Windows 10" };
        int sw = (cw - 16) / 3;
        int sy = cy + 58, sx0 = cx;
        ui_text(cx, cy + 46, "OS STYLE", t->text_mute, 1);
        for (int i = 0; i < 3; i++)
            draw_button(sx0 + i * (sw + 8), sy, sw, 30, stl[i],
                        cu_style == i ? UI_BTN_PRIMARY : UI_BTN_NORMAL, mx, my);

        int ty = cy + 103, thw = 70;
        ui_text(cx, cy + 92, "THEME", t->text_mute, 1);
        draw_button(cx, ty, thw, 26, "Dark", cu_dark ? UI_BTN_PRIMARY : UI_BTN_NORMAL, mx, my);
        draw_button(cx + thw + 8, ty, thw, 26, "Light", !cu_dark ? UI_BTN_PRIMARY : UI_BTN_NORMAL, mx, my);
        int ax = cx + 2 * thw + 34;
        ui_text(ax, cy + 92, "ACCENT COLOR", t->text_mute, 1);
        for (int i = 0; i < 6; i++) {
            int acx = ax + 16 + i * 38, acy = ty + 13;
            int dx = mx - acx, dy = my - acy;
            int hov = (dx * dx + dy * dy) <= 16 * 16;
            if (cu_accent == i) {
                console_ring(acx, acy, 16, 2, cu_accents[i]);
                console_ring(acx, acy, 13, 1, t->border2);
            }
            console_circle(acx, acy, 10, cu_accents[i]);
            if (cu_accent == i) ui_check(acx, acy, ui_lum(cu_accents[i]) > 168 ? 0x0E1626 : 0xFFFFFF);
            else if (hov) console_ring(acx, acy, 12, 1, t->text_dim);
        }

        ui_text(cx, cy + 136, "WALLPAPER", t->text_mute, 1);
        int total = 5 * CU_THUMB_W + 4 * CU_THUMB_GAP;
        int x0 = cx + (cw - total) / 2;
        int y0 = cy + 148;
        for (int i = 0; i < UI_WALL_COUNT; i++) {
            int col = i % 5, row = i / 5;
            int bx = x0 + col * (CU_THUMB_W + CU_THUMB_GAP);
            int by = y0 + row * CU_CELL_H;
            int sel = (cu_wall == i);
            int hov = ui_hover(bx, by, CU_THUMB_W, CU_THUMB_H + 12);
            console_round(bx, by, CU_THUMB_W, CU_THUMB_H, 7, t->surface2);
            console_blit_scaled_round(bx, by, CU_THUMB_W, CU_THUMB_H, 7,
                                      ui_wall_thumb(i), UI_THUMB_W, UI_THUMB_H);
            console_round_border(bx, by, CU_THUMB_W, CU_THUMB_H, 7, sel ? 2 : 1,
                                 sel ? t->accent : (hov ? t->border2 : t->border), 255);
            ui_text_fit_c(bx + CU_THUMB_W / 2, by + CU_THUMB_H + 5, CU_THUMB_W + 8,
                          ui_wall_name(i), sel ? t->accent_hi : (hov ? t->text : t->text_dim), 1);
        }
        draw_button(b1x, b1y, 160, 40, "Continue", UI_BTN_PRIMARY, mx, my);
    } else if (istate == ST_DONE) {
        console_circle(cx + 24, cy + 26, 20, t->success_soft);
        console_ring(cx + 24, cy + 26, 20, 2, t->success);
        console_line(cx + 14, cy + 27, cx + 22, cy + 35, 3, t->success);
        console_line(cx + 22, cy + 35, cx + 35, cy + 18, 3, t->success);
        ui_text(cx + 58, cy + 4, "CaspianFS ready", t->text, 3);
        ui_text(cx + 60, cy + 33, "Data volume initialized. Boot from the live ISO.", t->text_dim, 1);

        int sy = cy + 72;
        ui_card(cx, sy, cw, 146, 12);
        ui_text(cx + 16, sy + 14, "WHAT'S NEXT", t->text_mute, 1);
        int ly = sy + 38;
        console_circle(cx + 22, ly + 4, 3, t->accent);
        if (root_pw_set) ui_text(cx + 34, ly, "Root password is set. Sign in as the administrator.", t->text_dim, 1);
        else ui_text(cx + 34, ly, "Root password was skipped. Set one in Settings.", t->text_dim, 1);
        ly += 24;
        console_circle(cx + 22, ly + 4, 3, t->accent);
        if (done_user) {
            char ub[72]; int p = 0;
            const char *a = "Personal account created: ";
            while (*a) ub[p++] = *a++;
            const char *u = done_uname; while (*u) ub[p++] = *u++;
            ub[p] = 0;
            ui_text(cx + 34, ly, ub, t->text_dim, 1);
        } else {
            ui_text(cx + 34, ly, "No personal account added. Create one in Settings.", t->text_dim, 1);
        }
        ly += 24;
        console_circle(cx + 22, ly + 4, 3, t->accent);
        if (cu_saved) ui_text(cx + 34, ly, "Desktop style and appearance saved to desktop.conf.", t->text_dim, 1);
        else ui_text(cx + 34, ly, "Customize themes, accents and wallpapers from Settings.", t->text_dim, 1);
        ly += 24;
        console_circle(cx + 22, ly + 4, 3, t->accent);
        ui_text(cx + 34, ly, "Desktop files are stored on the CaspianFS disk.", t->text_dim, 1);

        draw_button(b1x, b1y, 160, 40, "Finish", UI_BTN_PRIMARY, mx, my);
    }

    ui_set_mouse(mx, my);
    ui_draw_cursor(mx, my);
}

static void ins_progress(int W, int H, int mx, int my) {
    ins_draw(W, H, mx, my);
    console_present_all();
    int rc = installer_storage_install();
    if (rc) { set_install_error(rc); return; }
    users_init();
    user_set_current("root");
    istate = ST_ROOT_PW;
    clear_input();
}

static void finish_customize(void) {
    cu_saved = (settings_apply_custom(cu_style, cu_dark, cu_accent, cu_wall) == FS_OK);
    istate = ST_DONE;
    clear_input();
}

static void do_submit(void) {
    if (install_failed) return;
    if (istate == ST_ROOT_PW) {
        if (inlen == 0) { set_err("Password cannot be empty."); return; }
        str_copy(pw_a, inbuf, 40);
        istate = ST_ROOT_PW2; clear_input(); return;
    }
    if (istate == ST_ROOT_PW2) {
        if (strcmp(inbuf, pw_a) != 0) {
            set_err("Passwords do not match. Try again.");
            inbuf[0] = 0; inlen = 0;
            return;
        }
        user_set_current("root");
        int rc = users_set_pw_cur_checked(pw_a);
        if (rc) { set_install_error(rc); return; }
        root_pw_set = 1;
        istate = ST_USER_NAME; clear_input(); return;
    }
    if (istate == ST_USER_NAME) {
        if (inlen == 0) { done_user = 0; istate = ST_CUSTOMIZE; clear_input(); return; }
        int ok = inlen <= 15;
        for (int i = 0; i < inlen && ok; i++) {
            char c = inbuf[i];
            if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_')) ok = 0;
        }
        if (ok && !strcmp(inbuf, "root")) ok = 0;
        if (ok && user_valid_name(inbuf)) ok = 0;
        if (!ok) { set_err("Invalid or existing username. Leave blank to skip."); return; }
        str_copy(uname_pending, inbuf, 16);
        istate = ST_USER_PW; clear_input(); return;
    }
    if (istate == ST_USER_PW) {
        if (inlen == 0) { set_err("Password cannot be empty."); return; }
        str_copy(pw_a, inbuf, 40);
        istate = ST_USER_PW2; clear_input(); return;
    }
    if (istate == ST_USER_PW2) {
        if (strcmp(inbuf, pw_a) != 0) {
            set_err("Passwords do not match. Try again.");
            inbuf[0] = 0; inlen = 0;
            return;
        }
        user_set_current("root");
        int rc = user_add_checked(uname_pending, pw_a);
        if (rc) { set_install_error(rc); return; }
        user_set_current("root");
        str_copy(done_uname, uname_pending, 16);
        done_user = 1;
        istate = ST_CUSTOMIZE; clear_input(); return;
    }
}

/* returns 1 when the installer wants to close */
static int handle_key(int k, int W, int H, int mx, int my) {
    if (istate == ST_CONFIRM) {
        if (k == 27) return 1;
        if (k == '\n' && ata_sector_count() != 0) {
            int rc = installer_storage_validate(0);
            if (rc) set_install_error(rc);
            else { istate = ST_PROGRESS; ins_progress(W, H, mx, my); }
        }
        return 0;
    }
    if (istate == ST_DONE) {
        if (k == '\n' || k == 27 || k == ' ') return 1;
        return 0;
    }
    if (istate == ST_CUSTOMIZE) {
        if (k == '\n' || k == ' ') { finish_customize(); return 0; }
        if (k == 27) { istate = ST_DONE; clear_input(); return 0; }
        return 0;
    }
    if (!has_input()) return 0;
    if (install_failed) return k == 27;
    if (k == 27) {
        if (istate == ST_ROOT_PW || istate == ST_ROOT_PW2) {
            set_err("Root password is required.");
            return 0;
        }
        if (istate == ST_USER_NAME) {
            done_user = 0;
            istate = ST_CUSTOMIZE;
            clear_input();
            return 0;
        }
        istate = ST_CUSTOMIZE;
        clear_input();
        return 0;
    }
    if (k == '\n') { do_submit(); return 0; }
    if (k == '\b') { if (inlen > 0) inbuf[--inlen] = 0; set_err(0); return 0; }
    if (k >= 32 && k < 127) {
        if (inlen < (istate == ST_USER_NAME ? 15 : 31)) {
            if (istate == ST_USER_NAME && (k == '/' || k == ' ' || k == ':')) return 0;
            inbuf[inlen++] = (char)k; inbuf[inlen] = 0; set_err(0);
        }
    }
    return 0;
}

static int handle_click(int W, int H, int mx, int my) {
    (void)W; (void)H;
    int b1x, b1y, b2x, b2y;
    ins_geom(&b1x, &b1y, &b2x, &b2y);
    int in_b1 = mx >= b1x && mx < b1x + 160 && my >= b1y && my < b1y + 40;
    int in_b2 = mx >= b2x && mx < b2x + 160 && my >= b2y && my < b2y + 40;
    if (istate == ST_CONFIRM) {
        if (ata_sector_count() == 0) { if (in_b1) return 1; return 0; }
        if (in_b2) return 1;
        if (in_b1) {
            int rc = installer_storage_validate(0);
            if (rc) set_install_error(rc);
            else { istate = ST_PROGRESS; ins_progress(W, H, mx, my); }
        }
        return 0;
    }
    if (istate == ST_DONE) return in_b1 ? 1 : 0;
    if (istate == ST_CUSTOMIZE) {
        int cx = fx + 30, cy = fy + INS_HEADER + 22, cw = INS_W - 60;
        int sw = (cw - 16) / 3, sy = cy + 58;
        if (my >= sy && my < sy + 30) {
            for (int i = 0; i < 3; i++) {
                int bx = cx + i * (sw + 8);
                if (mx >= bx && mx < bx + sw) { cu_style = i; return 0; }
            }
        }
        int ty = cy + 103, thw = 70;
        if (my >= ty && my < ty + 26) {
            if (mx >= cx && mx < cx + thw) { cu_dark = 1; return 0; }
            if (mx >= cx + thw + 8 && mx < cx + 2 * thw + 8) { cu_dark = 0; return 0; }
        }
        int ax = cx + 2 * thw + 34;
        for (int i = 0; i < 6; i++) {
            int acx = ax + 16 + i * 38, acy = ty + 13;
            int dx = mx - acx, dy = my - acy;
            if (dx * dx + dy * dy <= 16 * 16) { cu_accent = i; return 0; }
        }
        int total = 5 * CU_THUMB_W + 4 * CU_THUMB_GAP;
        int x0 = cx + (cw - total) / 2, y0 = cy + 148;
        for (int i = 0; i < UI_WALL_COUNT; i++) {
            int col = i % 5, row = i / 5;
            int bx = x0 + col * (CU_THUMB_W + CU_THUMB_GAP);
            int by = y0 + row * CU_CELL_H;
            if (mx >= bx && mx < bx + CU_THUMB_W && my >= by && my < by + CU_THUMB_H + 12) {
                cu_wall = i; return 0;
            }
        }
        if (in_b1) finish_customize();
        return 0;
    }
    if (has_input()) {
        if (install_failed) return 0;
        if (in_b1) { do_submit(); return 0; }
        if (in_b2 && istate == ST_USER_NAME) {
            istate = ST_CUSTOMIZE;
            done_user = 0;
            clear_input();
            return 0;
        }
    }
    return 0;
}

void installer_run(void) {
    uint64_t W64 = 0, H64 = 0;
    console_pixels(&W64, &H64);
    int W = (int)W64, H = (int)H64;
    istate = ST_CONFIRM;
    clear_input();
    pw_a[0] = 0; uname_pending[0] = 0; done_user = 0; done_uname[0] = 0;
    install_failed = 0; root_pw_set = 0; cu_saved = 0;
    cu_style = wm_style();
    cu_dark = theme_dark;
    cu_accent = accent_idx;
    cu_wall = wall_idx;

    int mx = 0, my = 0, ml = 0, mr = 0;
    int last_mx = -1, last_my = -1, last_ml = -1, last_spin = -1;
    int need = 1, hover_stale = 0;
    uint64_t last_full = 0;
    for (;;) {
        int dirty = 0;
        for (;;) {
            int k = kb_getkey();
            if (k < 0) break;
            dirty = 1;
            if (handle_key(k, W, H, mx, my)) return;
        }
        mouse_poll(&mx, &my, &ml, &mr);
        mouse_clamp(W, H);
        if (ml != last_ml) dirty = 1;
        int moved = mx != last_mx || my != last_my;
        int sp = spin();
        if (sp != last_spin && has_input()) dirty = 1;
        {
            int cx, cy, cb;
            while (mouse_pop_click(&cx, &cy, &cb)) {
                dirty = 1;
                if (cb == 1 && handle_click(W, H, cx, cy)) return;
            }
        }
        ui_set_mouse(mx, my);
        if (moved) hover_stale = 1;
        /* Hover highlights need a full redraw, so cap those at 10 per second. */
        if (need || dirty || (hover_stale && pit_ticks() - last_full >= 10)) {
            last_full = pit_ticks(); hover_stale = 0;
            ins_draw(W, H, mx, my);
            console_present_all();
            need = 0;
            last_mx = mx; last_my = my; last_ml = ml; last_spin = sp;
        } else if (moved) {
            ui_cursor_move(mx, my);
            last_mx = mx; last_my = my;
        }
        __asm__ volatile("hlt");
    }
}
