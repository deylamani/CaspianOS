#include <stdint.h>
#include "caspian_app.h"

#define TASK_LIMIT 8
#define TASK_TEXT 48
#define TASK_FILE "apps/tasks"

typedef struct {
    uint8_t done;
    char text[TASK_TEXT];
} task_t;

static const caspian_app_api_v1_t *task_api;
static int32_t task_window = -1;
static task_t tasks[TASK_LIMIT];
static uint32_t task_count;
static int32_t selected;
static char draft[TASK_TEXT];
static uint32_t draft_length;
static int32_t task_status;
static int32_t input_focus = 1;

static void task_save(void) {
    char encoded[TASK_LIMIT * (TASK_TEXT + 2)];
    uint32_t used = 0;
    for (uint32_t i = 0; i < task_count; i++) {
        encoded[used++] = tasks[i].done ? '1' : '0';
        encoded[used++] = ' ';
        for (uint32_t j = 0; tasks[i].text[j]; j++)
            encoded[used++] = tasks[i].text[j];
        encoded[used++] = '\n';
    }
    task_status = task_api->storage_write(TASK_FILE, encoded, used);
}

static void task_load(void) {
    char encoded[TASK_LIMIT * (TASK_TEXT + 2)];
    uint32_t size = 0;
    task_count = 0;
    task_status = task_api->storage_read(TASK_FILE, encoded, sizeof(encoded), &size);
    if (task_status == CASPIAN_APP_ERR_NOT_FOUND) {
        task_status = CASPIAN_APP_OK;
        return;
    }
    if (task_status != CASPIAN_APP_OK) return;
    if (size > sizeof(encoded)) {
        task_status = CASPIAN_APP_ERR_IO;
        return;
    }

    uint32_t pos = 0;
    while (pos < size) {
        uint32_t end = pos;
        while (end < size && encoded[end] != '\n') end++;
        if (end - pos < 3 || (encoded[pos] != '0' && encoded[pos] != '1') ||
            encoded[pos + 1] != ' ' || end - pos - 2 >= TASK_TEXT ||
            task_count == TASK_LIMIT) {
            task_count = 0;
            task_status = CASPIAN_APP_ERR_IO;
            return;
        }
        task_t *task = &tasks[task_count++];
        task->done = encoded[pos] == '1';
        uint32_t length = end - pos - 2;
        for (uint32_t i = 0; i < length; i++) task->text[i] = encoded[pos + 2 + i];
        task->text[length] = 0;
        pos = end < size ? end + 1 : end;
    }
}

static void task_add(void) {
    if (!draft_length) return;
    if (task_count == TASK_LIMIT) {
        task_status = CASPIAN_APP_ERR_FULL;
        return;
    }
    tasks[task_count].done = 0;
    for (uint32_t i = 0; i < draft_length; i++) tasks[task_count].text[i] = draft[i];
    tasks[task_count].text[draft_length] = 0;
    selected = (int32_t)task_count++;
    draft_length = 0;
    draft[0] = 0;
    task_save();
}

static void task_draw(int32_t id, int32_t x, int32_t y, int32_t width, int32_t height) {
    (void)id;
    (void)height;
    task_api->fill_rect(x, y, width, height, 0xF5F7FB);
    task_api->draw_text(x + 16, y + 12, "Task List", 0x243247, 2);
    task_api->draw_text(x + 16, y + 44, "Type a task, Enter to add; Up/Down selects.", 0x40516A, 1);
    task_api->fill_rect(x + 16, y + 64, width - 32, 30, 0xFFFFFF);
    task_api->draw_text(x + 24, y + 73, draft_length ? draft : "New task...", 0x243247, 1);
    for (uint32_t i = 0; i < task_count; i++) {
        int32_t row_y = y + 104 + (int32_t)i * 25;
        task_api->fill_rect(x + 16, row_y, width - 32, 23,
                            (int32_t)i == selected ? 0xDCEBFA : 0xFFFFFF);
        task_api->draw_text(x + 24, row_y + 6, tasks[i].done ? "[x]" : "[ ]",
                            tasks[i].done ? 0x20724B : 0x40516A, 1);
        task_api->draw_text(x + 54, row_y + 6, tasks[i].text,
                            tasks[i].done ? 0x788596 : 0x243247, 1);
    }
    task_api->draw_text(x + 16, y + 316, "Space: done  D: delete  CFS saves automatically",
                        0x40516A, 1);
    if (task_status == CASPIAN_APP_OK)
        task_api->draw_text(x + 16, y + 338, "Saved locally.", 0x20724B, 1);
    else if (task_status == CASPIAN_APP_ERR_NO_FILESYSTEM)
        task_api->draw_text(x + 16, y + 338, "CaspianFS is not mounted; changes are temporary.",
                            0xA33232, 1);
    else if (task_status == CASPIAN_APP_ERR_FULL)
        task_api->draw_text(x + 16, y + 338, "Task list is full (8 items).", 0xA33232, 1);
    else
        task_api->draw_text(x + 16, y + 338, "Storage error; last change may not be saved.",
                            0xA33232, 1);
}

static void task_key(int32_t id, int32_t key) {
    (void)id;
    if (key == '\n') task_add();
    else if (key == '\b' && draft_length) draft[--draft_length] = 0;
    else if (key == CASPIAN_APP_KEY_UP && selected > 0) selected--;
    else if (key == CASPIAN_APP_KEY_DOWN && selected + 1 < (int32_t)task_count) selected++;
    else if (key == ' ' && draft_length == 0 && task_count) {
        tasks[selected].done ^= 1;
        task_save();
    }
    else if (input_focus && key >= 32 && key <= 126 &&
             draft_length + 1 < TASK_TEXT) {
        draft[draft_length++] = (char)key;
        draft[draft_length] = 0;
    } else if (!input_focus && (key == ' ' || key == 'x' || key == 'X') && task_count) {
        tasks[selected].done ^= 1;
        task_save();
    } else if (!input_focus && (key == 'd' || key == 'D') && task_count) {
        for (uint32_t i = (uint32_t)selected; i + 1 < task_count; i++) tasks[i] = tasks[i + 1];
        task_count--;
        if (selected >= (int32_t)task_count) selected = task_count ? (int32_t)task_count - 1 : 0;
        task_save();
    }
}

static void task_click(int32_t id, int32_t x, int32_t y) {
    (void)id;
    (void)x;
    if (y >= 64 && y < 94) {
        input_focus = 1;
        return;
    }
    if (y < 104 || y >= 104 + TASK_LIMIT * 25) return;
    input_focus = 0;
    uint32_t row = (uint32_t)(y - 104) / 25;
    if (row >= task_count) return;
    selected = (int32_t)row;
    tasks[row].done ^= 1;
    task_save();
}

static int32_t task_open(const caspian_app_api_v1_t *api) {
    if (!api || api->abi_version != CASPIAN_APP_ABI_V1 ||
        api->struct_size < sizeof(caspian_app_api_v1_t)) return -1;
    task_api = api;
    if (task_window >= 0 && api->window_is_open(task_window)) {
        api->window_focus(task_window);
        return task_window;
    }
    draft_length = 0;
    draft[0] = 0;
    selected = 0;
    input_focus = 1;
    task_load();
    task_window = api->window_open("Task List", 170, 100, 390, 420,
                                   task_draw, task_key, task_click);
    return task_window;
}

CASPIAN_APP_REGISTER(caspian_task_list) = {
    .abi_version = CASPIAN_APP_ABI_V1,
    .struct_size = sizeof(caspian_app_v1_t),
    .id = "task-list",
    .title = "Task List",
    .open = task_open
};
