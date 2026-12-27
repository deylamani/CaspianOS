#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define CASPIAN_APP_REGISTER(symbol) const caspian_app_v1_t symbol
#include "caspian_app.h"

#include "../kernel/apps/task-list/main.c"
#include "../kernel/apps/unit-converter/main.c"
#include "../kernel/apps/csv-viewer/main.c"

typedef struct {
    char path[32];
    uint8_t data[4096];
    uint32_t size;
    int used;
} mock_file_t;

static mock_file_t files[4];
static int mounted = 1;
static int window_opened;
static int32_t mock_window_id;
static int32_t next_window_id = 1;
static caspian_app_draw_fn mock_draw;
static caspian_app_key_fn mock_key;
static caspian_app_click_fn mock_click;
static char drawn_text[8192];

static int32_t mock_window_open(const char *title, int32_t x, int32_t y,
                                int32_t width, int32_t height,
                                caspian_app_draw_fn draw, caspian_app_key_fn key,
                                caspian_app_click_fn click) {
    (void)title;
    (void)x;
    (void)y;
    (void)width;
    (void)height;
    mock_draw = draw;
    mock_key = key;
    mock_click = click;
    window_opened = 1;
    mock_window_id = next_window_id++;
    return mock_window_id;
}

static int32_t mock_window_is_open(int32_t id) {
    return window_opened && id == mock_window_id;
}

static void mock_window_focus(int32_t id) { (void)id; }
static void mock_window_close(int32_t id) { (void)id; window_opened = 0; }
static void mock_fill_rect(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color) {
    (void)x; (void)y; (void)w; (void)h; (void)color;
}

static void mock_draw_text(int32_t x, int32_t y, const char *text,
                           uint32_t color, int32_t scale) {
    (void)x; (void)y; (void)color; (void)scale;
    size_t used = strlen(drawn_text);
    size_t remain = sizeof(drawn_text) - used;
    if (remain > 1) snprintf(drawn_text + used, remain, "%s\n", text);
}

static int32_t mock_storage_mounted(void) { return mounted; }

static mock_file_t *find_file(const char *path) {
    for (uint32_t i = 0; i < sizeof(files) / sizeof(files[0]); i++)
        if (files[i].used && strcmp(files[i].path, path) == 0) return &files[i];
    return NULL;
}

static int32_t mock_storage_read(const char *path, void *buffer, uint32_t capacity,
                                uint32_t *size_out) {
    if (!mounted) return CASPIAN_APP_ERR_NO_FILESYSTEM;
    mock_file_t *file = find_file(path);
    if (!file) return CASPIAN_APP_ERR_NOT_FOUND;
    if (file->size > capacity) return CASPIAN_APP_ERR_TOO_BIG;
    if (file->size) memcpy(buffer, file->data, file->size);
    if (size_out) *size_out = file->size;
    return CASPIAN_APP_OK;
}

static int32_t mock_storage_write(const char *path, const void *buffer, uint32_t size) {
    if (!mounted) return CASPIAN_APP_ERR_NO_FILESYSTEM;
    mock_file_t *file = find_file(path);
    if (!file) {
        for (uint32_t i = 0; i < sizeof(files) / sizeof(files[0]); i++)
            if (!files[i].used) { file = &files[i]; break; }
    }
    if (!file || size > sizeof(file->data)) return CASPIAN_APP_ERR_NO_SPACE;
    if (strlen(path) >= sizeof(file->path)) return CASPIAN_APP_ERR_BAD_PATH;
    strcpy(file->path, path);
    if (size) memcpy(file->data, buffer, size);
    file->size = size;
    file->used = 1;
    return CASPIAN_APP_OK;
}

static int32_t mock_storage_delete(const char *path) {
    mock_file_t *file = find_file(path);
    if (!file) return CASPIAN_APP_ERR_NOT_FOUND;
    file->used = 0;
    return CASPIAN_APP_OK;
}

static const caspian_app_api_v1_t test_api = {
    .abi_version = CASPIAN_APP_ABI_V1,
    .struct_size = sizeof(caspian_app_api_v1_t),
    .window_open = mock_window_open,
    .window_is_open = mock_window_is_open,
    .window_focus = mock_window_focus,
    .window_close = mock_window_close,
    .fill_rect = mock_fill_rect,
    .draw_text = mock_draw_text,
    .storage_mounted = mock_storage_mounted,
    .storage_read = mock_storage_read,
    .storage_write = mock_storage_write,
    .storage_delete = mock_storage_delete
};

static void reset_draw_text(void) { drawn_text[0] = 0; }

static void test_task_list_persistence(void) {
    assert(task_open(&test_api) >= 0);
    const char *task = "Buy milk";
    for (uint32_t i = 0; task[i]; i++) mock_key(task_window, task[i]);
    mock_key(task_window, '\n');
    assert(task_count == 1 && strcmp(tasks[0].text, task) == 0);
    mock_key(task_window, ' ');
    assert(tasks[0].done == 1);
    assert(find_file(TASK_FILE) != NULL);

    window_opened = 0;
    assert(task_open(&test_api) >= 0);
    assert(task_count == 1 && tasks[0].done == 1);
    assert(strcmp(tasks[0].text, task) == 0);
}

static void test_unit_converter(void) {
    window_opened = 0;
    assert(converter_open(&test_api) >= 0);
    mock_key(convert_window, '1');
    mock_key(convert_window, '\n');
    reset_draw_text();
    mock_draw(convert_window, 0, 0, 390, 410);
    assert(strstr(drawn_text, "3.28") != NULL);

    converter_click(convert_window, 260, 90);
    mock_key(convert_window, 'c');
    mock_key(convert_window, '4');
    mock_key(convert_window, '0');
    mock_key(convert_window, '\n');
    reset_draw_text();
    mock_draw(convert_window, 0, 0, 390, 410);
    assert(strstr(drawn_text, "104.00") != NULL);

    converter_click(convert_window, 260, 90);
    mock_key(convert_window, 'c');
    mock_key(convert_window, '1');
    mock_key(convert_window, '.');
    mock_key(convert_window, '2');
    mock_key(convert_window, '3');
    mock_key(convert_window, '4');
    mock_key(convert_window, '\n');
    assert(conversion_status != 0);
}

static void test_csv_viewer_read_only(void) {
    static const char csv[] = "name,value\nalpha,10\nbeta,20\n";
    assert(mock_storage_write("sample.csv", csv, sizeof(csv) - 1) == CASPIAN_APP_OK);
    window_opened = 0;
    assert(csv_open(&test_api) >= 0);
    const char *path_text = "sample.csv";
    for (uint32_t i = 0; path_text[i]; i++) mock_key(csv_window, path_text[i]);
    mock_key(csv_window, '\n');
    assert(data_size == sizeof(csv) - 1);
    reset_draw_text();
    mock_draw(csv_window, 0, 0, 620, 470);
    assert(strstr(drawn_text, "name,value") != NULL);
    assert(strstr(drawn_text, "alpha,10") != NULL);
    assert(strstr(drawn_text, "beta,20") != NULL);
    assert(find_file("sample.csv")->size == sizeof(csv) - 1);

    mock_key(csv_window, '\b');
    mock_key(csv_window, '\n');
    assert(csv_status == CASPIAN_APP_ERR_NOT_FOUND);
}

int main(void) {
    test_task_list_persistence();
    test_unit_converter();
    test_csv_viewer_read_only();
    puts("Native app host tests passed.");
    return 0;
}
