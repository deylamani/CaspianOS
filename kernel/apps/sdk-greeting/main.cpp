#include <stdint.h>
#include "caspian_app.h"

static const caspian_app_api_v1_t *app_api;
static int32_t window_id = -1;
static uint32_t activations;

extern "C" void sdk_greeting_draw(int32_t id, int32_t x, int32_t y,
                                  int32_t width, int32_t height) {
    (void)id;
    app_api->fill_rect(x, y, width, height, 0xF3F7FC);
    app_api->draw_text(x + 18, y + 20, "C++ built-in app", 0x243247, 2);
    app_api->draw_text(x + 18, y + 58, "Press Space or click to count.", 0x40516A, 1);
    char value[11];
    uint32_t number = activations;
    uint32_t length = 0;
    do {
        value[length++] = static_cast<char>('0' + number % 10);
        number /= 10;
    } while (number && length < sizeof(value) - 1);
    for (uint32_t i = 0; i < length / 2; i++) {
        char c = value[i];
        value[i] = value[length - i - 1];
        value[length - i - 1] = c;
    }
    value[length] = 0;
    app_api->draw_text(x + 18, y + 92, value, 0x153E75, 3);
}

extern "C" void sdk_greeting_key(int32_t id, int32_t key) {
    (void)id;
    if (key == ' ' && activations < UINT32_MAX) activations++;
}

extern "C" void sdk_greeting_click(int32_t id, int32_t x, int32_t y) {
    (void)id;
    (void)x;
    (void)y;
    if (activations < UINT32_MAX) activations++;
}

extern "C" int32_t sdk_greeting_open(const caspian_app_api_v1_t *api) {
    if (!api || api->abi_version != CASPIAN_APP_ABI_V1 ||
        api->struct_size < sizeof(caspian_app_api_v1_t)) return -1;
    app_api = api;
    if (window_id >= 0 && api->window_is_open(window_id)) {
        api->window_focus(window_id);
        return window_id;
    }
    activations = 0;
    window_id = api->window_open("C++ Greeting", 220, 160, 340, 230,
                                 sdk_greeting_draw, sdk_greeting_key,
                                 sdk_greeting_click);
    return window_id;
}

CASPIAN_APP_REGISTER(caspian_cpp_greeting) = {
    CASPIAN_APP_ABI_V1,
    sizeof(caspian_app_v1_t),
    "cpp-greeting",
    "C++ Greeting",
    sdk_greeting_open
};
