#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "kernel/include/fs.h"
#include "kernel/include/cpk.h"

#define TEST_FILES 32
typedef struct {
    char name[32];
    uint8_t *data;
    uint32_t size;
} test_file_t;

static test_file_t files[TEST_FILES];
static int file_count;
static int writes_until_failure = -1;
static int fail_next_delete;

void *kmalloc(size_t size) { return malloc(size); }
void kfree(void *ptr) { free(ptr); }
void kprintf(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    vprintf(fmt, args);
    va_end(args);
}

int fs_mounted(void) { return 1; }
int fs_size(const char *name, uint32_t *size) {
    for (int i = 0; i < file_count; i++) {
        if (!strcmp(files[i].name, name)) {
            *size = files[i].size;
            return FS_OK;
        }
    }
    return FS_ERR_NOTFOUND;
}
int fs_read(const char *name, void *buffer, uint32_t max, uint32_t *size_out) {
    for (int i = 0; i < file_count; i++) {
        if (!strcmp(files[i].name, name)) {
            if (files[i].size > max) return FS_ERR_TOOBIG;
            if (files[i].size) memcpy(buffer, files[i].data, files[i].size);
            if (size_out) *size_out = files[i].size;
            return FS_OK;
        }
    }
    return FS_ERR_NOTFOUND;
}
int fs_write(const char *name, const void *data, uint32_t size) {
    if (writes_until_failure >= 0) {
        if (writes_until_failure == 0) {
            writes_until_failure = -1;
            return FS_ERR_SPACE;
        }
        writes_until_failure--;
    }
    int slot = -1;
    for (int i = 0; i < file_count; i++)
        if (!strcmp(files[i].name, name)) { slot = i; break; }
    if (slot < 0) {
        if (file_count == TEST_FILES || strlen(name) > 31) return FS_ERR_FULL;
        slot = file_count++;
        strcpy(files[slot].name, name);
    }
    uint8_t *copy = size ? malloc(size) : NULL;
    if (size && !copy) return FS_ERR_SPACE;
    if (size) memcpy(copy, data, size);
    free(files[slot].data);
    files[slot].data = copy;
    files[slot].size = size;
    return FS_OK;
}
int fs_delete(const char *name) {
    if (fail_next_delete) {
        fail_next_delete = 0;
        return FS_ERR_IO;
    }
    for (int i = 0; i < file_count; i++) {
        if (!strcmp(files[i].name, name)) {
            free(files[i].data);
            int last = --file_count;
            if (i != last) files[i] = files[last];
            memset(&files[last], 0, sizeof(files[last]));
            return FS_OK;
        }
    }
    return FS_ERR_NOTFOUND;
}
int fs_nth(int n, const char **name, uint32_t *size) {
    if (n < 0 || n >= file_count) return -1;
    *name = files[n].name;
    *size = files[n].size;
    return 0;
}

#ifdef memcpy
#undef memcpy
#endif
#ifdef memset
#undef memset
#endif
#ifdef memmove
#undef memmove
#endif
#include "../kernel/cpk.c"

static void package_path(const char *name, char *path) {
    static const char digits[] = "0123456789abcdef";
    uint32_t hash = 2166136261u;
    for (const unsigned char *p = (const unsigned char *)name; *p; p++)
        hash = (hash ^ *p) * 16777619u;
    path[0] = 'p'; path[1] = '/';
    for (int i = 0; i < 8; i++) path[2 + i] = digits[(hash >> (28 - 4 * i)) & 15];
    path[10] = 0;
}

static void write_v1(const char *path, const char *name, const char *version,
                     const char *description, const uint8_t *payload, uint32_t size) {
    char header[256];
    int len = snprintf(header, sizeof(header),
        "CPK/1\nname=%s\nversion=%s\ndescription=%s\npayload-size=%u\n\n",
        name, version, description, size);
    assert(len > 0 && (size_t)len < sizeof(header));
    uint8_t *package = malloc((size_t)len + size);
    assert(package);
    memcpy(package, header, (size_t)len);
    memcpy(package + len, payload, size);
    assert(fs_write(path, package, (uint32_t)len + size) == FS_OK);
    free(package);
}

static void expect_file(const char *name, const uint8_t *data, uint32_t size) {
    uint32_t found_size = 0;
    assert(fs_size(name, &found_size) == FS_OK);
    assert(found_size == size);
    uint8_t *found = size ? malloc(size) : NULL;
    assert(!size || found);
    assert(fs_read(name, found, size, NULL) == FS_OK);
    assert(!size || !memcmp(found, data, size));
    free(found);
}

int main(void) {
    static const char legacy[] =
        "package name = hello\nversion = 1.0\ndescription = legacy package\n"
        "payload:\nold payload";
    static const uint8_t binary_payload[] = { 0x00, 0x41, 0xff, 0x0a, 0x7f };
    static const uint8_t newer_payload[] = { 0x10, 0x20, 0x30 };
    char installed_path[16];

    assert(fs_write("cpk/hello.cpk", legacy, sizeof(legacy) - 1) == FS_OK);
    write_v1("cpk/hello-1.2.cpk", "hello", "1.2", "binary tool",
             binary_payload, sizeof(binary_payload));
    assert(fs_write("cpk/bad.cpk", "CPK/1\nname=bad\n\nbad", 19) == FS_OK);
    assert(cpk_repo_count() == 1);
    char repo_name[32], repo_version[32], repo_description[16];
    assert(cpk_repo_info(0, repo_name, sizeof(repo_name), repo_version,
                         sizeof(repo_version), repo_description,
                         sizeof(repo_description)));
    assert(!strcmp(repo_name, "hello"));
    assert(!strcmp(repo_version, "1.2"));
    assert(cpk_repo_info(1, repo_name, sizeof(repo_name), repo_version,
                         sizeof(repo_version), repo_description,
                         sizeof(repo_description)) == 0);
    assert(cpk_update_one("hello") == -1);
    assert(cpk_install("hello") == 0);
    assert(cpk_is_installed("hello"));
    package_path("hello", installed_path);
    expect_file(installed_path, binary_payload, sizeof(binary_payload));
    assert(cpk_update_one("hello") == 1);

    write_v1("cpk/hello-1.10.cpk", "hello", "1.10", "new payload",
             newer_payload, sizeof(newer_payload));
    assert(cpk_repo_count() == 1);
    writes_until_failure = 1;
    assert(cpk_update_one("hello") == -1);
    expect_file(installed_path, binary_payload, sizeof(binary_payload));
    assert(cpk_update_one("hello") == 0);
    expect_file(installed_path, newer_payload, sizeof(newer_payload));
    fail_next_delete = 1;
    assert(cpk_remove("hello") == -1);
    assert(cpk_is_installed("hello"));
    expect_file(installed_path, newer_payload, sizeof(newer_payload));
    writes_until_failure = 0;
    assert(cpk_remove("hello") == -1);
    assert(cpk_is_installed("hello"));
    expect_file(installed_path, newer_payload, sizeof(newer_payload));
    assert(cpk_remove("hello") == 0);
    assert(!cpk_is_installed("hello"));
    assert(fs_size(installed_path, &(uint32_t){0}) == FS_ERR_NOTFOUND);

    write_v1("cpk/fresh.cpk", "fresh", "1.0.0", "rollback test", newer_payload,
             sizeof(newer_payload));
    writes_until_failure = 1;
    assert(cpk_install("fresh") == -1);
    assert(!cpk_is_installed("fresh"));
    package_path("fresh", installed_path);
    assert(fs_size(installed_path, &(uint32_t){0}) == FS_ERR_NOTFOUND);

    assert(fs_write(CPK_DB, "legacy\n", 7) == FS_OK);
    assert(cpk_is_installed("legacy"));
    write_v1("cpk/legacy.cpk", "legacy", "2.0", "migration", newer_payload,
             sizeof(newer_payload));
    assert(cpk_update_one("legacy") == 0);
    assert(cpk_is_installed("legacy"));
    package_path("legacy", installed_path);
    expect_file(installed_path, newer_payload, sizeof(newer_payload));
    assert(cpk_repo_count() == 3);

    assert(cpk_install("../bad") == -1);
    puts("CPK host tests passed");
    for (int i = 0; i < file_count; i++) free(files[i].data);
    return 0;
}
