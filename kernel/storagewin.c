#include <stdint.h>
#include "storagewin.h"
#include "ui.h"
#include "wm.h"
#include "console.h"
#include "kstring.h"
#include "keyboard.h"
#include "fs.h"
#include "ata.h"

#define ST_ROWS 7
#define ST_ROW_H 27

static int st_id = -1;
static int st_top;

static int st_count(void) {
    int count = 0;
    const char *name;
    uint32_t size;
    while (fs_nth(count, &name, &size) == 0) count++;
    return count;
}

static void st_draw(int id, int x, int y, int w, int h) {
    (void)id;
    const ui_theme_t *t = ui_theme();
    int total_files = fs_mounted() ? st_count() : 0;
    int max_top = total_files - ST_ROWS;
    if (max_top < 0) max_top = 0;
    if (st_top > max_top) st_top = max_top;

    ui_card(x + 14, y + 12, w - 28, 92, 13);
    ui_text(x + 28, y + 24, "DISK", t->accent_hi, 1);
    if (ata_sector_count()) {
        ui_text_fit(x + 28, y + 44, w - 56, ata_model(), t->text, 1);
        char capacity[48]; int p = ui_itoa((uint64_t)ata_sector_count() / 2048, capacity);
        (void)p;
        size_t n = strlen(capacity);
        if (n < sizeof(capacity) - 4) {
            capacity[n++] = ' '; capacity[n++] = 'M'; capacity[n++] = 'i'; capacity[n++] = 'B';
            capacity[n] = 0;
        }
        ui_text_fit_r(x + w - 28, y + 68, w - 56, capacity, t->text_dim, 1);
    } else {
        ui_text(x + 28, y + 48, "No supported ATA disk detected", t->warn, 1);
    }

    int card_y = y + 116, card_h = h - 132;
    if (card_h < 170) card_h = 170;
    ui_card(x + 14, card_y, w - 28, card_h, 13);
    ui_text(x + 28, card_y + 14, "CASPIANFS FILES", t->accent_hi, 1);
    if (!fs_mounted()) {
        ui_text(x + 28, card_y + 50, "Filesystem is not mounted. Format a disk with 'format yes'.",
                t->text_dim, 1);
        ui_text(x + 28, card_y + 74, "Formatting erases the disk.", t->warn, 1);
        return;
    }

    uint32_t files = 0, data_sectors = 0, free_sectors = 0;
    fs_stats(&files, &data_sectors, &free_sectors);
    char summary[96]; int p = ui_itoa(files, summary);
    const char *middle = " files  |  ";
    while (*middle) summary[p++] = *middle++;
    p += ui_itoa((uint64_t)free_sectors * 512, summary + p);
    const char *suffix = " bytes free";
    while (*suffix) summary[p++] = *suffix++;
    summary[p] = 0;
    ui_text_fit(x + 28, card_y + 38, w - 56, summary, t->text_dim, 1);
    ui_separator(x + 28, card_y + 60, w - 56);

    int first = st_top, last = first + ST_ROWS;
    for (int i = first; i < last; i++) {
        const char *name;
        uint32_t size;
        if (fs_nth(i, &name, &size) != 0) break;
        int ry = card_y + 72 + (i - first) * ST_ROW_H;
        if (ui_hover(x + 24, ry - 3, w - 48, ST_ROW_H - 1))
            console_round(x + 24, ry - 3, w - 48, ST_ROW_H - 1, 5, t->surface2);
        ui_icon(UI_ICON_DOC, x + 28, ry + 1, 16);
        ui_text_fit(x + 54, ry + 3, w - 160, name, t->text, 1);
        char size_text[24];
        ui_format_size(size, size_text);
        ui_text_r(x + w - 28, ry + 3, size_text, t->text_dim, 1);
    }
    if (total_files == 0)
        ui_text(x + 28, card_y + 88, "No files on the mounted filesystem.", t->text_mute, 1);
    if (max_top > 0) {
        char page[32];
        int pn = ui_itoa(st_top + 1, page);
        page[pn++] = '/'; page[pn++] = 0;
        int n = ui_itoa(max_top + 1, page + pn);
        page[pn + n] = 0;
        ui_text_r(x + w - 28, card_y + card_h - 22, page, t->text_mute, 1);
    }
    (void)data_sectors;
}

static void st_key(int id, int key) {
    (void)id;
    int max_top = st_count() - ST_ROWS;
    if (max_top < 0) max_top = 0;
    if (key == KEY_UP && st_top > 0) st_top--;
    else if (key == KEY_DOWN && st_top < max_top) st_top++;
    else if (key == KEY_PGUP) { st_top -= ST_ROWS; if (st_top < 0) st_top = 0; }
    else if (key == KEY_PGDN) { st_top += ST_ROWS; if (st_top > max_top) st_top = max_top; }
    else if (key == KEY_HOME) st_top = 0;
    else if (key == KEY_END) st_top = max_top;
}
static void st_click(int id, int x, int y) { (void)id; (void)x; (void)y; }

int storagewin_open(void) {
    if (st_id >= 0 && wm_is_open_as(st_id, "Storage")) { wm_focus(st_id); return st_id; }
    st_id = wm_open("Storage", 240, 96, 580, 460, st_draw, st_key, st_click);
    if (st_id >= 0) wm_set_icon(st_id, UI_ICON_FILES);
    st_top = 0;
    return st_id;
}

int storagewin_id(void) { return st_id; }

void storagewin_scroll(int delta) {
    if (st_id < 0 || !wm_is_open_as(st_id, "Storage")) return;
    int max_top = st_count() - ST_ROWS;
    if (max_top < 0) max_top = 0;
    st_top -= delta;
    if (st_top < 0) st_top = 0;
    if (st_top > max_top) st_top = max_top;
}
