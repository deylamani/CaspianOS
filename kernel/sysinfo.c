#include <stdint.h>
#include "sysinfo.h"
#include "ui.h"
#include "wm.h"
#include "console.h"
#include "kstring.h"
#include "pit.h"
#include "pmm.h"
#include "heap.h"
#include "fs.h"
#include "ata.h"
#include "version.h"

static int si_id = -1;

static void si_num(char *out, int *pos, uint64_t value) {
    char digits[24];
    int count = 0;
    if (!value) digits[count++] = '0';
    while (value) { digits[count++] = (char)('0' + value % 10); value /= 10; }
    while (count) out[(*pos)++] = digits[--count];
}

static void si_label_value(int x, int y, int w, const char *label, const char *value) {
    const ui_theme_t *t = ui_theme();
    ui_text_fit(x, y, w - 150, label, t->text_dim, 1);
    ui_text_fit_r(x + w, y, w - 150, value, t->text, 1);
}

static void si_cpu(char *vendor, char *model) {
    uint32_t a, b, c, d;
    __asm__ volatile("cpuid" : "=a"(a), "=b"(b), "=c"(c), "=d"(d) : "a"(0), "c"(0));
    memcpy(vendor, &b, 4); memcpy(vendor + 4, &d, 4);
    memcpy(vendor + 8, &c, 4); vendor[12] = 0;
    __asm__ volatile("cpuid" : "=a"(a), "=b"(b), "=c"(c), "=d"(d)
                     : "a"(0x80000000u), "c"(0));
    if (a < 0x80000004u) {
        memcpy(model, "CPUID brand unavailable", 24);
        model[24] = 0;
        return;
    }
    for (uint32_t i = 0; i < 3; i++) {
        __asm__ volatile("cpuid" : "=a"(a), "=b"(b), "=c"(c), "=d"(d)
                         : "a"(0x80000002u + i), "c"(0));
        memcpy(model + 16 * i, &a, 4); memcpy(model + 16 * i + 4, &b, 4);
        memcpy(model + 16 * i + 8, &c, 4); memcpy(model + 16 * i + 12, &d, 4);
    }
    model[48] = 0;
}

static void si_draw(int id, int x, int y, int w, int h) {
    (void)id; (void)h;
    const ui_theme_t *t = ui_theme();
    char vendor[13], model[49];
    si_cpu(vendor, model);
    const char *model_text = model;
    while (*model_text == ' ') model_text++;

    ui_text(x + 18, y + 8, "System Information", t->accent_hi, 2);
    ui_text_r(x + w - 18, y + 13, "CaspianOS v" CASPIAN_VERSION, t->text_mute, 1);
    ui_card(x + 14, y + 38, w - 28, 64, 14);
    ui_text(x + 28, y + 43, "PROCESSOR", t->accent_hi, 1);
    ui_text_fit(x + 28, y + 58, w - 56, model_text, t->text, 2);
    ui_text_fit(x + 28, y + 82, w - 56, vendor, t->text_dim, 1);

    int gap = 12, card_w = (w - 40) / 2;
    int left = x + 14, right = left + card_w + gap, top = y + 114;
    ui_card(left, top, card_w, 136, 12);
    ui_text(left + 14, top + 14, "MEMORY", t->accent_hi, 1);
    uint64_t total_mb10 = pmm_usable_count() * 10 / 256;
    uint64_t free_mb10 = pmm_free_count() * 10 / 256;
    char value[48]; int p = 0;
    si_num(value, &p, free_mb10 / 10); value[p++] = '.'; value[p++] = (char)('0' + free_mb10 % 10);
    memcpy(value + p, " MiB", 4); p += 4;
    value[p] = 0;
    si_label_value(left + 14, top + 42, card_w - 28, "Free", value);
    p = 0; si_num(value, &p, total_mb10 / 10); value[p++] = '.'; value[p++] = (char)('0' + total_mb10 % 10);
    memcpy(value + p, " MiB", 4); p += 4;
    value[p] = 0;
    si_label_value(left + 14, top + 68, card_w - 28, "Usable", value);
    p = 0; si_num(value, &p, heap_free_bytes() / 1024); value[p] = 0;
    si_label_value(left + 14, top + 94, card_w - 28, "Kernel heap free KiB", value);

    ui_card(right, top, card_w, 136, 12);
    ui_text(right + 14, top + 14, "STORAGE", t->accent_hi, 1);
    if (ata_sector_count()) {
        ui_text_fit(right + 14, top + 42, card_w - 28, ata_model(), t->text, 1);
        p = 0; si_num(value, &p, ata_sector_count() / 2048); value[p] = 0;
        si_label_value(right + 14, top + 68, card_w - 28, "Disk MiB", value);
    } else {
        ui_text(right + 14, top + 44, "No supported ATA disk", t->text_dim, 1);
    }
    if (fs_mounted()) {
        uint32_t files = 0, sectors = 0, free_sectors = 0;
        fs_stats(&files, &sectors, &free_sectors);
        (void)sectors; (void)free_sectors;
        p = 0; si_num(value, &p, files); value[p] = 0;
        si_label_value(right + 14, top + 94, card_w - 28, "CaspianFS files", value);
    } else {
        ui_text(right + 14, top + 94, "CaspianFS not mounted", t->warn, 1);
    }

    int bottom_y = top + 150;
    ui_card(x + 14, bottom_y, w - 28, 82, 12);
    ui_text(x + 28, bottom_y + 14, "SYSTEM", t->accent_hi, 1);
    char uptime[48]; p = 0;
    uint64_t seconds = pit_ticks() / 100;
    si_num(uptime, &p, seconds / 3600); uptime[p++] = ':';
    if ((seconds / 60) % 60 < 10) uptime[p++] = '0';
    si_num(uptime, &p, (seconds / 60) % 60); uptime[p++] = ':';
    if (seconds % 60 < 10) uptime[p++] = '0';
    si_num(uptime, &p, seconds % 60); uptime[p] = 0;
    si_label_value(x + 28, bottom_y + 40, w - 56, "Uptime", uptime);
}

static void si_key(int id, int key) { (void)id; (void)key; }
static void si_click(int id, int x, int y) { (void)id; (void)x; (void)y; }

int sysinfo_open(void) {
    if (si_id >= 0 && wm_is_open_as(si_id, "System Information")) { wm_focus(si_id); return si_id; }
    si_id = wm_open("System Information", 190, 82, 640, 430,
                    si_draw, si_key, si_click);
    if (si_id >= 0) wm_set_icon(si_id, UI_ICON_TASKS);
    return si_id;
}
