#include <stdint.h>
#include "caspian_app.h"

static const char storage_path[] = "apps/sdk-count";
static const caspian_app_api_v1_t *app_api;
static int32_t window_id = -1;
static uint32_t counter;
static int32_t storage_status;

static void u32_text(uint32_t value, char out[11]) {
    char reverse[10];
    uint32_t count = 0;
    do {
        reverse[count++] = (char)('0' + value % 10);
        value /= 10;
    } while (value && count < sizeof(reverse));
    for (uint32_t i = 0; i < count; i++) out[i] = reverse[count - i - 1];
    out[count] = 0;
}

static void save_counter(void) {
    if (!app_api || !app_api->storage_mounted()) {
        storage_status = CASPIAN_APP_ERR_NO_FILESYSTEM;
        return;
    }
    storage_status = app_api->storage_write(storage_path, &counter, sizeof(counter));
}

static void change_counter(int reset) {
    if (reset) counter = 0;
    else if (counter < UINT32_MAX) counter++;
    save_counter();
}

static void sdk_counter_draw(int32_t id, int32_t x, int32_t y,
                             int32_t width, int32_t height) {
    (void)id;
    (void)width;
    (void)height;
    app_api->fill_rect(x, y, width, height, 0xF5F7FB);
    app_api->draw_text(x + 18, y + 18, "Caspian native app ABI v1", 0x243247, 2);
    char value[11];
    u32_text(counter, value);
    app_api->draw_text(x + 18, y + 62, "Persistent click count:", 0x40516A, 1);
    app_api->draw_text(x + 18, y + 82, value, 0x153E75, 3);
    app_api->fill_rect(x + 18, y + 136, 124, 38, 0x3DA5F4);
    app_api->draw_text(x + 39, y + 148, "Add one", 0xFFFFFF, 1);
    app_api->fill_rect(x + 154, y + 136, 124, 38, 0xD9E2EF);
    app_api->draw_text(x + 182, y + 148, "Reset", 0x243247, 1);
    if (storage_status == CASPIAN_APP_OK)
        app_api->draw_text(x + 18, y + 194, "Saved in local CaspianFS.", 0x20724B, 1);
    else
        app_api->draw_text(x + 18, y + 194, "No mounted CFS; count is temporary.", 0xA33232, 1);
}

static void sdk_counter_key(int32_t id, int32_t key) {
    (void)id;
    if (key == '+' || key == ' ' || key == '\n') change_counter(0);
    else if (key == 'r' || key == 'R') change_counter(1);
}

static void sdk_counter_click(int32_t id, int32_t x, int32_t y) {
    (void)id;
    if (y >= 136 && y < 174 && x >= 18 && x < 142) change_counter(0);
    else if (y >= 136 && y < 174 && x >= 154 && x < 278) change_counter(1);
}

static int32_t sdk_counter_open(const caspian_app_api_v1_t *api) {
    if (!api || api->abi_version != CASPIAN_APP_ABI_V1 ||
        api->struct_size < sizeof(caspian_app_api_v1_t)) return -1;
    app_api = api;
    if (window_id >= 0 && api->window_is_open(window_id)) {
        api->window_focus(window_id);
        return window_id;
    }

    counter = 0;
    uint32_t stored_size = 0;
    storage_status = api->storage_read(storage_path, &counter, sizeof(counter), &stored_size);
    if (storage_status == CASPIAN_APP_ERR_NOT_FOUND) {
        counter = 0;
        storage_status = CASPIAN_APP_OK;
    } else if (storage_status == CASPIAN_APP_OK && stored_size != sizeof(counter)) {
        counter = 0;
        storage_status = CASPIAN_APP_ERR_IO;
    }
    window_id = api->window_open("SDK Counter", 170, 130, 330, 290,
                                 sdk_counter_draw, sdk_counter_key, sdk_counter_click);
    return window_id;
}

CASPIAN_APP_REGISTER(caspian_sdk_counter) = {
    .abi_version = CASPIAN_APP_ABI_V1,
    .struct_size = sizeof(caspian_app_v1_t),
    .id = "sdk-counter",
    .title = "SDK Counter",
    .open = sdk_counter_open
};
