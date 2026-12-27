#include <stdint.h>
#include "caspian_app.h"

#define CSV_PATH_LIMIT 32
#define CSV_DATA_LIMIT 4095
#define CSV_ROWS 12
static const caspian_app_api_v1_t *csv_api;
static int32_t csv_window = -1;
static char path[CSV_PATH_LIMIT];
static uint32_t path_length;
static char data[CSV_DATA_LIMIT + 1];
static uint32_t data_size;
static uint32_t row_offsets[CSV_DATA_LIMIT / 2 + 1];
static uint32_t row_count;
static uint32_t top_row;
static int32_t csv_status;

static void scan_rows(void) {
    row_count = 0;
    row_offsets[row_count++] = 0;
    for (uint32_t i = 0; i < data_size; i++) {
        if (data[i] == '\r') data[i] = ' ';
        if (data[i] == '\n' && i + 1 < data_size && row_count < CSV_DATA_LIMIT / 2)
            row_offsets[row_count++] = i + 1;
    }
}

static void csv_load(void) {
    uint32_t size = 0;
    csv_status = csv_api->storage_read(path, data, CSV_DATA_LIMIT, &size);
    if (csv_status != CASPIAN_APP_OK) {
        data_size = 0;
        row_count = 0;
        return;
    }
    data_size = size;
    data[data_size] = 0;
    top_row = 0;
    scan_rows();
}

static void csv_draw(int32_t id, int32_t x, int32_t y, int32_t width, int32_t height) {
    (void)id;
    (void)height;
    csv_api->fill_rect(x, y, width, height, 0xF5F7FB);
    csv_api->draw_text(x + 16, y + 12, "CSV Viewer", 0x243247, 2);
    csv_api->draw_text(x + 16, y + 44, "Enter a CaspianFS path, then press Enter to load.", 0x40516A, 1);
    csv_api->fill_rect(x + 16, y + 64, width - 32, 30, 0xFFFFFF);
    csv_api->draw_text(x + 24, y + 73, path_length ? path : "file.csv",
                       0x243247, 1);
    if (!row_count) {
        const char *message = "No file loaded.";
        if (csv_status == CASPIAN_APP_ERR_NOT_FOUND) message = "File not found.";
        else if (csv_status == CASPIAN_APP_ERR_NO_FILESYSTEM) message = "CaspianFS is not mounted.";
        else if (csv_status == CASPIAN_APP_ERR_TOO_BIG) message = "File exceeds 4095-byte preview limit.";
        else if (csv_status != CASPIAN_APP_OK) message = "Could not read file.";
        csv_api->draw_text(x + 16, y + 112, message,
                           csv_status == CASPIAN_APP_OK ? 0x40516A : 0xA33232, 1);
    } else {
        uint32_t visible = row_count - top_row;
        if (visible > CSV_ROWS) visible = CSV_ROWS;
        for (uint32_t r = 0; r < visible; r++) {
            uint32_t row = top_row + r;
            uint32_t begin = row_offsets[row];
            uint32_t end = begin;
            while (end < data_size && data[end] != '\n') end++;
            int32_t ry = y + 110 + (int32_t)r * 23;
            csv_api->fill_rect(x + 16, ry, width - 32, 21,
                               (r & 1) ? 0xFFFFFF : 0xE8EFF6);
            char number[6];
            uint32_t n = row + 1, digits = 0;
            char reverse[5];
            do {
                reverse[digits++] = (char)('0' + n % 10);
                n /= 10;
            } while (n && digits < sizeof(reverse));
            uint32_t p = 0;
            while (digits) number[p++] = reverse[--digits];
            number[p] = 0;
            csv_api->draw_text(x + 20, ry + 5, number, 0x40516A, 1);
            if (end - begin > 70) end = begin + 70;
            char line[71];
            uint32_t length = end - begin;
            for (uint32_t i = 0; i < length; i++) {
                unsigned char c = (unsigned char)data[begin + i];
                line[i] = c >= 32 && c <= 126 ? (char)c : ' ';
            }
            line[length] = 0;
            csv_api->draw_text(x + 56, ry + 5, line, 0x243247, 1);
        }
        csv_api->draw_text(x + 16, y + 394, "Up/Down scrolls rows; the preview is read-only.",
                           0x40516A, 1);
    }
    csv_api->draw_text(x + 16, y + height - 25, "CSV rows are shown as stored; no file is modified.",
                       0x788596, 1);
}

static void csv_key(int32_t id, int32_t key) {
    (void)id;
    if (key == '\n' && path_length) csv_load();
    else if (key == '\b' && path_length) path[--path_length] = 0;
    else if (key == CASPIAN_APP_KEY_UP && top_row) top_row--;
    else if (key == CASPIAN_APP_KEY_DOWN && top_row + CSV_ROWS < row_count) top_row++;
    else if (key == CASPIAN_APP_KEY_PAGE_UP) top_row = top_row > CSV_ROWS ? top_row - CSV_ROWS : 0;
    else if (key == CASPIAN_APP_KEY_PAGE_DOWN) {
        uint32_t max_top = row_count > CSV_ROWS ? row_count - CSV_ROWS : 0;
        top_row = top_row + CSV_ROWS < max_top ? top_row + CSV_ROWS : max_top;
    } else if (key >= 32 && key <= 126 && path_length + 1 < CSV_PATH_LIMIT) {
        path[path_length++] = (char)key;
        path[path_length] = 0;
    }
}

static void csv_click(int32_t id, int32_t x, int32_t y) {
    (void)id;
    (void)x;
    if (y >= 64 && y < 94 && path_length) csv_load();
}

static int32_t csv_open(const caspian_app_api_v1_t *api) {
    if (!api || api->abi_version != CASPIAN_APP_ABI_V1 ||
        api->struct_size < sizeof(caspian_app_api_v1_t)) return -1;
    csv_api = api;
    if (csv_window >= 0 && api->window_is_open(csv_window)) {
        api->window_focus(csv_window);
        return csv_window;
    }
    path_length = 0;
    path[0] = 0;
    data_size = 0;
    row_count = 0;
    top_row = 0;
    csv_status = CASPIAN_APP_OK;
    csv_window = api->window_open("CSV Viewer", 125, 75, 620, 470,
                                  csv_draw, csv_key, csv_click);
    return csv_window;
}

CASPIAN_APP_REGISTER(caspian_csv_viewer) = {
    .abi_version = CASPIAN_APP_ABI_V1,
    .struct_size = sizeof(caspian_app_v1_t),
    .id = "csv-viewer",
    .title = "CSV Viewer",
    .open = csv_open
};
