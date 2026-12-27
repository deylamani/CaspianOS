#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CASPIAN_APP_ABI_V1 1u
#define CASPIAN_APP_MAX_ID 31u
#define CASPIAN_APP_MAX_TITLE 31u
#define CASPIAN_APP_MAX_REGISTERED 14u

enum {
    CASPIAN_APP_KEY_UP = 0x100,
    CASPIAN_APP_KEY_DOWN,
    CASPIAN_APP_KEY_LEFT,
    CASPIAN_APP_KEY_RIGHT,
    CASPIAN_APP_KEY_HOME,
    CASPIAN_APP_KEY_END,
    CASPIAN_APP_KEY_DELETE,
    CASPIAN_APP_KEY_PAGE_UP,
    CASPIAN_APP_KEY_PAGE_DOWN,
    CASPIAN_APP_KEY_START,
    CASPIAN_APP_KEY_F10,
    CASPIAN_APP_KEY_ALT_TAB
};

enum {
    CASPIAN_APP_OK = 0,
    CASPIAN_APP_ERR_NO_DISK = -1,
    CASPIAN_APP_ERR_NO_FILESYSTEM = -2,
    CASPIAN_APP_ERR_NOT_FOUND = -3,
    CASPIAN_APP_ERR_FULL = -4,
    CASPIAN_APP_ERR_NO_SPACE = -5,
    CASPIAN_APP_ERR_IO = -6,
    CASPIAN_APP_ERR_BAD_PATH = -7,
    CASPIAN_APP_ERR_TOO_BIG = -8,
    CASPIAN_APP_ERR_EXISTS = -9
};

typedef void (*caspian_app_draw_fn)(int32_t window_id, int32_t x, int32_t y,
                                    int32_t width, int32_t height);
typedef void (*caspian_app_key_fn)(int32_t window_id, int32_t key);
typedef void (*caspian_app_click_fn)(int32_t window_id, int32_t x, int32_t y);

typedef struct caspian_app_api_v1 {
    uint32_t abi_version;
    uint32_t struct_size;
    int32_t (*window_open)(const char *title, int32_t x, int32_t y,
                           int32_t width, int32_t height,
                           caspian_app_draw_fn draw, caspian_app_key_fn key,
                           caspian_app_click_fn click);
    int32_t (*window_is_open)(int32_t window_id);
    void (*window_focus)(int32_t window_id);
    void (*window_close)(int32_t window_id);
    void (*fill_rect)(int32_t x, int32_t y, int32_t width, int32_t height,
                      uint32_t rgb);
    void (*draw_text)(int32_t x, int32_t y, const char *text, uint32_t rgb,
                      int32_t scale);
    int32_t (*storage_mounted)(void);
    int32_t (*storage_read)(const char *path, void *buffer, uint32_t capacity,
                            uint32_t *size_out);
    int32_t (*storage_write)(const char *path, const void *buffer, uint32_t size);
    int32_t (*storage_delete)(const char *path);
} caspian_app_api_v1_t;

typedef struct caspian_app_v1 {
    uint32_t abi_version;
    uint32_t struct_size;
    const char *id;
    const char *title;
    int32_t (*open)(const caspian_app_api_v1_t *api);
} caspian_app_v1_t;

void caspian_app_registry_init(void);
uint32_t caspian_app_count(void);
uint32_t caspian_app_rejected_count(void);
const caspian_app_v1_t *caspian_app_at(uint32_t index);
int32_t caspian_app_launch(uint32_t index);

#ifdef __cplusplus
}
#define CASPIAN_APP_EXTERN_C extern "C"
#else
#define CASPIAN_APP_EXTERN_C
#endif

#ifndef CASPIAN_APP_REGISTER
#if defined(__GNUC__)
#define CASPIAN_APP_REGISTER(symbol) \
    CASPIAN_APP_EXTERN_C const caspian_app_v1_t symbol \
        __attribute__((used, section(".caspian_apps"), aligned(8)))
#else
#error "Caspian app registration requires a GNU-compatible section attribute"
#endif
#endif
