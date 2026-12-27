#include <stddef.h>
#include <stdint.h>
#include "caspian_app.h"
#include "console.h"
#include "fs.h"
#include "ui.h"
#include "wm.h"
#include "kstring.h"

extern const caspian_app_v1_t __caspian_apps_start[];
extern const caspian_app_v1_t __caspian_apps_end[];

static const caspian_app_v1_t *registered[CASPIAN_APP_MAX_REGISTERED];
static uint32_t registered_count;
static uint32_t rejected_count;
static const char *native_window_title[WM_MAX];

static int bounded_len(const char *s, uint32_t max, uint32_t *length) {
    if (!s) return 0;
    uint32_t n = 0;
    while (n <= max && s[n]) n++;
    if (n == 0 || n > max) return 0;
    *length = n;
    return 1;
}

static int valid_id(const char *id) {
    uint32_t length;
    if (!bounded_len(id, CASPIAN_APP_MAX_ID, &length)) return 0;
    if (id[0] == '.' || id[length - 1] == '.') return 0;
    for (uint32_t i = 0; i < length; i++) {
        char c = id[i];
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
              c == '-' || c == '_' || c == '.')) return 0;
    }
    return 1;
}

static int valid_title(const char *title) {
    uint32_t length;
    if (!bounded_len(title, CASPIAN_APP_MAX_TITLE, &length)) return 0;
    for (uint32_t i = 0; i < length; i++)
        if ((unsigned char)title[i] < 0x20 || (unsigned char)title[i] > 0x7e)
            return 0;
    return 1;
}

static int same_string(const char *a, const char *b) {
    uint32_t i = 0;
    while (a[i] && b[i] && a[i] == b[i]) i++;
    return a[i] == b[i];
}

static int32_t app_window_open(const char *title, int32_t x, int32_t y,
                               int32_t width, int32_t height,
                               caspian_app_draw_fn draw, caspian_app_key_fn key,
                               caspian_app_click_fn click) {
    int32_t id = wm_open(title, x, y, width, height, draw, key, click);
    if (id >= 0 && id < WM_MAX) native_window_title[id] = title;
    return id;
}

static int32_t app_window_is_open(int32_t window_id) {
    if (!wm_is_open(window_id)) return 0;
    if (window_id < 0 || window_id >= WM_MAX || !native_window_title[window_id])
        return 0;
    return strcmp(wm_title(window_id), native_window_title[window_id]) == 0;
}

static void app_window_focus(int32_t window_id) {
    wm_focus(window_id);
}

static void app_window_close(int32_t window_id) {
    wm_close(window_id);
    if (window_id >= 0 && window_id < WM_MAX) native_window_title[window_id] = NULL;
}

static void app_fill_rect(int32_t x, int32_t y, int32_t width, int32_t height,
                          uint32_t rgb) {
    console_rect(x, y, width, height, rgb);
}

static void app_draw_text(int32_t x, int32_t y, const char *text, uint32_t rgb,
                          int32_t scale) {
    if (!text) return;
    if (scale < 1) scale = 1;
    if (scale > 4) scale = 4;
    ui_text(x, y, text, rgb, scale);
}

static int32_t app_storage_mounted(void) {
    return fs_mounted();
}

static int32_t app_storage_status(int status) {
    switch (status) {
    case FS_OK: return CASPIAN_APP_OK;
    case FS_ERR_NODISK: return CASPIAN_APP_ERR_NO_DISK;
    case FS_ERR_NOFS: return CASPIAN_APP_ERR_NO_FILESYSTEM;
    case FS_ERR_NOTFOUND: return CASPIAN_APP_ERR_NOT_FOUND;
    case FS_ERR_FULL: return CASPIAN_APP_ERR_FULL;
    case FS_ERR_SPACE: return CASPIAN_APP_ERR_NO_SPACE;
    case FS_ERR_IO: return CASPIAN_APP_ERR_IO;
    case FS_ERR_BADNAME: return CASPIAN_APP_ERR_BAD_PATH;
    case FS_ERR_TOOBIG: return CASPIAN_APP_ERR_TOO_BIG;
    case FS_ERR_EXISTS: return CASPIAN_APP_ERR_EXISTS;
    default: return CASPIAN_APP_ERR_IO;
    }
}

static int32_t app_storage_read(const char *path, void *buffer, uint32_t capacity,
                                uint32_t *size_out) {
    if (!fs_mounted()) return CASPIAN_APP_ERR_NO_FILESYSTEM;
    return app_storage_status(fs_read(path, buffer, capacity, size_out));
}

static int32_t app_storage_write(const char *path, const void *buffer, uint32_t size) {
    if (!fs_mounted()) return CASPIAN_APP_ERR_NO_FILESYSTEM;
    return app_storage_status(fs_write(path, buffer, size));
}

static int32_t app_storage_delete(const char *path) {
    if (!fs_mounted()) return CASPIAN_APP_ERR_NO_FILESYSTEM;
    return app_storage_status(fs_delete(path));
}

static const caspian_app_api_v1_t api_v1 = {
    .abi_version = CASPIAN_APP_ABI_V1,
    .struct_size = sizeof(caspian_app_api_v1_t),
    .window_open = app_window_open,
    .window_is_open = app_window_is_open,
    .window_focus = app_window_focus,
    .window_close = app_window_close,
    .fill_rect = app_fill_rect,
    .draw_text = app_draw_text,
    .storage_mounted = app_storage_mounted,
    .storage_read = app_storage_read,
    .storage_write = app_storage_write,
    .storage_delete = app_storage_delete
};

static int valid_descriptor(const caspian_app_v1_t *app) {
    if (app->abi_version != CASPIAN_APP_ABI_V1 ||
        app->struct_size < sizeof(caspian_app_v1_t) ||
        !valid_id(app->id) || !valid_title(app->title) || !app->open)
        return 0;
    for (uint32_t i = 0; i < registered_count; i++) {
        if (same_string(app->id, registered[i]->id) ||
            same_string(app->title, registered[i]->title)) return 0;
    }
    return 1;
}

void caspian_app_registry_init(void) {
    uintptr_t begin = (uintptr_t)__caspian_apps_start;
    uintptr_t end = (uintptr_t)__caspian_apps_end;
    registered_count = 0;
    rejected_count = 0;
    if (end < begin || (end - begin) % sizeof(caspian_app_v1_t)) {
        rejected_count = 1;
        return;
    }

    uint32_t count = (uint32_t)((end - begin) / sizeof(caspian_app_v1_t));
    for (uint32_t i = 0; i < count; i++) {
        const caspian_app_v1_t *app = &__caspian_apps_start[i];
        if (!valid_descriptor(app) || registered_count >= CASPIAN_APP_MAX_REGISTERED) {
            rejected_count++;
            continue;
        }
        registered[registered_count++] = app;
    }
}

uint32_t caspian_app_count(void) {
    return registered_count;
}

uint32_t caspian_app_rejected_count(void) {
    return rejected_count;
}

const caspian_app_v1_t *caspian_app_at(uint32_t index) {
    return index < registered_count ? registered[index] : NULL;
}

int32_t caspian_app_launch(uint32_t index) {
    const caspian_app_v1_t *app = caspian_app_at(index);
    if (!app || !app->open) return -1;
    return app->open(&api_v1);
}
