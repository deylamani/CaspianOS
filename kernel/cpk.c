#include <stdint.h>
#include <stddef.h>
#include "cpk.h"
#include "fs.h"
#include "console.h"
#include "kstring.h"
#include "heap.h"

#define CPK_DB          "var/cpk/installed"
#define CPK_MAX_HEADER  512
#define CPK_MAX_DESC    127
#define CPK_MAX_VERSION 31

typedef struct {
    char name[32];
    char version[32];
    char description[CPK_MAX_DESC + 1];
    uint32_t payload_offset;
    uint32_t payload_size;
} package_t;

static int ends_cpk(const char *name) {
    size_t len = strlen(name);
    if (len < 4) return 0;
    const char *ext = name + len - 4;
    return ext[0] == '.' && (ext[1] == 'c' || ext[1] == 'C') &&
           (ext[2] == 'p' || ext[2] == 'P') && (ext[3] == 'k' || ext[3] == 'K');
}

static uint8_t *read_file(const char *name, uint32_t *size) {
    uint32_t length;
    if (fs_size(name, &length) != FS_OK || length > FS_MAX_FILE) return NULL;
    uint8_t *buffer = kmalloc((size_t)length + 1);
    if (!buffer) return NULL;
    if (length && fs_read(name, buffer, length, NULL) != FS_OK) {
        kfree(buffer);
        return NULL;
    }
    buffer[length] = 0;
    *size = length;
    return buffer;
}

static int valid_package_name(const char *name) {
    if (!name || !name[0] || strlen(name) > 31 ||
        !strcmp(name, ".") || !strcmp(name, "..")) return 0;
    for (const char *p = name; *p; p++) {
        if (!( (*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') ||
               (*p >= '0' && *p <= '9') || *p == '-' || *p == '_' || *p == '.' ))
            return 0;
    }
    return 1;
}

static int valid_version(const char *version) {
    if (!version || !version[0] || strlen(version) > CPK_MAX_VERSION) return 0;
    for (const char *p = version; *p; p++)
        if ((unsigned char)*p < 0x21 || (unsigned char)*p > 0x7e || *p == '|')
            return 0;
    return 1;
}

static int valid_description(const char *description) {
    for (const unsigned char *p = (const unsigned char *)description; *p; p++)
        if (*p < 0x20 || *p > 0x7e || *p == '|') return 0;
    return 1;
}

static int copy_field(char *dst, size_t capacity, const uint8_t *src, size_t length) {
    if (length >= capacity) return 0;
    for (size_t i = 0; i < length; i++)
        if (src[i] == 0 || src[i] == '\r' || src[i] == '\n' || src[i] == '|')
            return 0;
    memcpy(dst, src, length);
    dst[length] = 0;
    return 1;
}

static int parse_decimal(const uint8_t *text, size_t length, uint32_t *value) {
    uint32_t n = 0;
    if (!length) return 0;
    for (size_t i = 0; i < length; i++) {
        if (text[i] < '0' || text[i] > '9') return 0;
        uint32_t digit = text[i] - '0';
        if (n > (FS_MAX_FILE - digit) / 10) return 0;
        n = n * 10 + digit;
    }
    *value = n;
    return 1;
}

static int parse_v1(const uint8_t *data, uint32_t size, package_t *pkg) {
    uint32_t pos = 0;
    int saw_name = 0, saw_version = 0, saw_desc = 0, saw_size = 0;
    uint32_t payload_size = 0;

    while (pos < size && pos < CPK_MAX_HEADER) {
        uint32_t start = pos;
        while (pos < size && data[pos] != '\n') pos++;
        uint32_t end = pos;
        if (end > start && data[end - 1] == '\r') end--;
        if (pos < size) pos++;
        uint32_t len = end - start;

        if (!len) {
            if (!saw_name || !saw_version || !saw_size ||
                payload_size == 0 || payload_size != size - pos) return 0;
            pkg->payload_offset = pos;
            pkg->payload_size = payload_size;
            return 1;
        }
        if (start == 0) {
            if (len != 5 || memcmp(data + start, "CPK/1", 5)) return 0;
            continue;
        }
        uint32_t eq = start;
        while (eq < end && data[eq] != '=') eq++;
        if (eq == end) return 0;
        uint32_t key_len = eq - start;
        uint32_t value_start = eq + 1;
        uint32_t value_len = end - value_start;

        if (key_len == 4 && !memcmp(data + start, "name", 4)) {
            if (saw_name || !copy_field(pkg->name, sizeof(pkg->name), data + value_start, value_len))
                return 0;
            saw_name = 1;
        } else if (key_len == 7 && !memcmp(data + start, "version", 7)) {
            if (saw_version || !copy_field(pkg->version, sizeof(pkg->version), data + value_start, value_len))
                return 0;
            saw_version = 1;
        } else if (key_len == 11 && !memcmp(data + start, "description", 11)) {
            if (saw_desc || !copy_field(pkg->description, sizeof(pkg->description),
                                        data + value_start, value_len)) return 0;
            saw_desc = 1;
        } else if (key_len == 12 && !memcmp(data + start, "payload-size", 12)) {
            if (saw_size || !parse_decimal(data + value_start, value_len, &payload_size))
                return 0;
            saw_size = 1;
        } else {
            return 0;
        }
    }
    return 0;
}

static int legacy_field(const uint8_t *line, uint32_t line_len, const char *key,
                        char *dst, size_t capacity) {
    uint32_t key_len = (uint32_t)strlen(key);
    uint32_t eq = 0;
    while (eq < line_len && line[eq] != '=') eq++;
    if (eq == line_len) return 0;
    while (eq && line[eq - 1] == ' ') eq--;
    if (eq != key_len || memcmp(line, key, key_len)) return 0;
    uint32_t start = eq;
    while (start < line_len && line[start] != '=') start++;
    if (start == line_len) return 0;
    start++;
    while (start < line_len && line[start] == ' ') start++;
    return copy_field(dst, capacity, line + start, line_len - start);
}

static int parse_legacy(const uint8_t *data, uint32_t size, package_t *pkg) {
    uint32_t pos = 0;
    int saw_name = 0, saw_version = 0, saw_payload = 0;
    while (pos < size) {
        uint32_t start = pos;
        while (pos < size && data[pos] != '\n') pos++;
        uint32_t end = pos;
        if (end > start && data[end - 1] == '\r') end--;
        if (pos < size) pos++;
        uint32_t len = end - start;
        if (len == 8 && !memcmp(data + start, "payload:", 8)) {
            if (!pos) return 0;
            pkg->payload_offset = pos;
            pkg->payload_size = size - pos;
            saw_payload = pkg->payload_size != 0;
            break;
        }
        if (legacy_field(data + start, len, "package name", pkg->name, sizeof(pkg->name)))
            saw_name = 1;
        else if (legacy_field(data + start, len, "version", pkg->version, sizeof(pkg->version)))
            saw_version = 1;
        else if (legacy_field(data + start, len, "description", pkg->description,
                              sizeof(pkg->description))) { }
        if (pos == size) break;
    }
    return saw_name && saw_version && saw_payload;
}

static int parse_package(const uint8_t *data, uint32_t size, package_t *pkg) {
    memset(pkg, 0, sizeof(*pkg));
    if (!data || !size) return 0;
    int ok = size >= 5 && !memcmp(data, "CPK/1", 5)
           ? parse_v1(data, size, pkg) : parse_legacy(data, size, pkg);
    return ok && valid_package_name(pkg->name) && valid_version(pkg->version) &&
           valid_description(pkg->description);
}

static uint32_t name_hash(const char *name) {
    uint32_t hash = 2166136261u;
    for (const unsigned char *p = (const unsigned char *)name; *p; p++)
        hash = (hash ^ *p) * 16777619u;
    return hash;
}

static void payload_path(const char *name, char *path) {
    static const char hex[] = "0123456789abcdef";
    uint32_t hash = name_hash(name);
    path[0] = 'p'; path[1] = '/';
    for (int i = 0; i < 8; i++)
        path[2 + i] = hex[(hash >> (28 - i * 4)) & 15];
    path[10] = 0;
}

static int db_line(const char *line, uint32_t len, char *name, char *version) {
    uint32_t name_len = 0;
    while (name_len < len && line[name_len] != '|') name_len++;
    if (!name_len || name_len > 31 ||
        !copy_field(name, 32, (const uint8_t *)line, name_len) ||
        !valid_package_name(name)) return 0;
    version[0] = 0;
    if (name_len == len) return 1;
    uint32_t ver_start = name_len + 1, ver_end = ver_start;
    while (ver_end < len && line[ver_end] != '|') ver_end++;
    if (!copy_field(version, 32, (const uint8_t *)line + ver_start, ver_end - ver_start))
        return 0;
    if (!valid_version(version)) return 0;
    if (ver_end < len) {
        if (len - ver_end != 9) return 0;
        uint32_t hash = 0;
        for (uint32_t i = ver_end + 1; i < len; i++) {
            char c = line[i];
            uint32_t digit;
            if (c >= '0' && c <= '9') digit = (uint32_t)(c - '0');
            else if (c >= 'a' && c <= 'f') digit = (uint32_t)(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') digit = (uint32_t)(c - 'A' + 10);
            else return 0;
            hash = (hash << 4) | digit;
        }
        if (hash != name_hash(name)) return 0;
    }
    return 1;
}

static int db_read(uint8_t **data, uint32_t *size) {
    int rc = fs_size(CPK_DB, size);
    if (rc == FS_ERR_NOTFOUND) {
        *data = NULL;
        *size = 0;
        return 0;
    }
    if (rc != FS_OK) return -1;
    *data = read_file(CPK_DB, size);
    return *data ? 1 : -1;
}

static int db_lookup(const char *wanted, char *version) {
    uint32_t size;
    uint8_t *data;
    int status = db_read(&data, &size);
    if (status <= 0) return status;
    const char *line = (const char *)data;
    int found = 0;
    while (*line) {
        const char *end = line;
        while (*end && *end != '\n') end++;
        char name[32], ver[32];
        if (db_line(line, (uint32_t)(end - line), name, ver) && !strcmp(name, wanted)) {
            if (version) memcpy(version, ver, strlen(ver) + 1);
            found = 1;
            break;
        }
        if (!*end) break;
        line = end + 1;
    }
    kfree(data);
    return found;
}

int cpk_is_installed(const char *name) {
    return valid_package_name(name) && db_lookup(name, NULL) > 0;
}

static int db_change(const char *name, const char *version, int add) {
    uint32_t old_size;
    uint8_t *old;
    int status = db_read(&old, &old_size);
    if (status < 0) return -1;
    if (old_size > FS_MAX_FILE - 80) {
        if (old) kfree(old);
        return -1;
    }
    uint32_t capacity = old_size + 80;
    uint8_t *next = kmalloc(capacity);
    if (!next) { if (old) kfree(old); return -1; }

    uint32_t out = 0;
    const char *line = status ? (const char *)old : "";
    while (*line) {
        const char *end = line;
        while (*end && *end != '\n') end++;
        char existing[32], existing_version[32];
        int matches = db_line(line, (uint32_t)(end - line), existing, existing_version) &&
                      !strcmp(existing, name);
        if (!matches) {
            uint32_t len = (uint32_t)(end - line);
            memcpy(next + out, line, len);
            out += len;
            if (*end) next[out++] = '\n';
        }
        if (!*end) break;
        line = end + 1;
    }
    if (add) {
        if (out && next[out - 1] != '\n') next[out++] = '\n';
        uint32_t len = (uint32_t)strlen(name);
        memcpy(next + out, name, len); out += len;
        next[out++] = '|';
        len = (uint32_t)strlen(version);
        memcpy(next + out, version, len); out += len;
        next[out++] = '|';
        static const char hex[] = "0123456789abcdef";
        uint32_t hash = name_hash(name);
        for (int i = 0; i < 8; i++) next[out++] = hex[(hash >> (28 - i * 4)) & 15];
        next[out++] = '\n';
    }
    int rc = fs_write(CPK_DB, next, out);
    kfree(next);
    if (old) kfree(old);
    return rc == FS_OK ? 0 : -1;
}

static int version_compare(const char *a, const char *b) {
    int numeric_a = 1, numeric_b = 1;
    for (const char *p = a; *p; p++) if ((*p < '0' || *p > '9') && *p != '.') numeric_a = 0;
    for (const char *p = b; *p; p++) if ((*p < '0' || *p > '9') && *p != '.') numeric_b = 0;
    if (!numeric_a || !numeric_b) return strcmp(a, b);

    while (*a || *b) {
        const char *ae = a, *be = b;
        while (*ae && *ae != '.') ae++;
        while (*be && *be != '.') be++;
        while (a < ae && *a == '0') a++;
        while (b < be && *b == '0') b++;
        size_t al = (size_t)(ae - a), bl = (size_t)(be - b);
        if (al != bl) return al < bl ? -1 : 1;
        int cmp = memcmp(a, b, al);
        if (cmp) return cmp < 0 ? -1 : 1;
        a = *ae ? ae + 1 : ae;
        b = *be ? be + 1 : be;
    }
    return 0;
}

static int find_latest(const char *name, char *filename, package_t *latest) {
    const char *entry;
    uint32_t file_size;
    int found = 0;
    for (int i = 0; fs_nth(i, &entry, &file_size) == 0; i++) {
        (void)file_size;
        if (!ends_cpk(entry)) continue;
        uint32_t size;
        uint8_t *data = read_file(entry, &size);
        if (!data) continue;
        package_t candidate;
        if (parse_package(data, size, &candidate) && !strcmp(candidate.name, name) &&
            (!found || version_compare(candidate.version, latest->version) > 0)) {
            *latest = candidate;
            size_t len = strlen(entry);
            memcpy(filename, entry, len + 1);
            found = 1;
        }
        kfree(data);
    }
    return found;
}

static int cpk_install_internal(const char *name, int update_only) {
    if (!valid_package_name(name)) {
        kprintf("cpk-get: invalid package name\n");
        return -1;
    }
    if (!fs_mounted()) {
        kprintf("cpk-get: no filesystem\n");
        return -1;
    }

    char source[32];
    package_t latest;
    if (!find_latest(name, source, &latest)) {
        kprintf("cpk-get: package '%s' not found in repository\n", name);
        return -1;
    }
    char current[32];
    int installed = db_lookup(name, current);
    if (installed < 0) {
        kprintf("cpk-get: could not read package database\n");
        return -1;
    }
    if (update_only && !installed) {
        kprintf("cpk-get: %s is not installed\n", name);
        return -1;
    }
    if (update_only && installed && current[0] &&
        version_compare(latest.version, current) <= 0) return 1;

    uint32_t size;
    uint8_t *data = read_file(source, &size);
    package_t pkg;
    if (!data || !parse_package(data, size, &pkg)) {
        if (data) kfree(data);
        kprintf("cpk-get: package changed or is invalid\n");
        return -1;
    }
    if (strcmp(pkg.name, name)) {
        kfree(data);
        kprintf("cpk-get: package name does not match the requested package\n");
        return -1;
    }

    char path[16];
    payload_path(name, path);
    uint32_t old_size = 0;
    int payload_rc = fs_size(path, &old_size);
    if (payload_rc != FS_OK && payload_rc != FS_ERR_NOTFOUND) {
        kfree(data);
        kprintf("cpk-get: could not inspect package payload\n");
        return -1;
    }
    int had_payload = payload_rc == FS_OK;
    uint8_t *old_payload = NULL;
    if (had_payload) {
        if (!installed) {
            kfree(data);
            kprintf("cpk-get: package payload path is already occupied\n");
            return -1;
        }
        old_payload = kmalloc((size_t)old_size + 1);
        if (!old_payload || (old_size && fs_read(path, old_payload, old_size, NULL) != FS_OK)) {
            if (old_payload) kfree(old_payload);
            kfree(data);
            kprintf("cpk-get: could not preserve the existing payload\n");
            return -1;
        }
    }
    if (fs_write(path, data + pkg.payload_offset, pkg.payload_size) != FS_OK) {
        if (old_payload) kfree(old_payload);
        kfree(data);
        kprintf("cpk-get: could not store package payload\n");
        return -1;
    }
    if (db_change(name, pkg.version, 1) != 0) {
        int rollback_ok = had_payload
            ? fs_write(path, old_payload, old_size) == FS_OK
            : fs_delete(path) == FS_OK;
        if (old_payload) kfree(old_payload);
        kfree(data);
        kprintf("cpk-get: could not update package database%s\n",
                rollback_ok ? "" : "; payload rollback failed");
        return -1;
    }

    if (old_payload) kfree(old_payload);
    kprintf("%s %s %s (from %s)\n", installed ? "Updated" : "Installed",
            pkg.name, pkg.version, source);
    kfree(data);
    return 0;
}

int cpk_install(const char *name) {
    return cpk_install_internal(name, 0);
}

int cpk_update_one(const char *name) {
    return cpk_install_internal(name, 1);
}

int cpk_remove(const char *name) {
    if (!valid_package_name(name)) {
        kprintf("cpk-get: invalid package name\n");
        return -1;
    }
    if (!fs_mounted()) {
        kprintf("cpk-get: no filesystem\n");
        return -1;
    }
    int installed = db_lookup(name, NULL);
    if (installed < 0) {
        kprintf("cpk-get: could not read package database\n");
        return -1;
    }
    if (!installed) {
        kprintf("cpk-get: %s is not installed\n", name);
        return -1;
    }
    char path[16];
    payload_path(name, path);
    uint32_t payload_size;
    int payload_rc = fs_size(path, &payload_size);
    if (payload_rc != FS_OK && payload_rc != FS_ERR_NOTFOUND) {
        kprintf("cpk-get: could not inspect package payload\n");
        return -1;
    }
    char version[32];
    if (!db_lookup(name, version)) return -1;
    if (db_change(name, "", 0) != 0) {
        kprintf("cpk-get: could not update package database\n");
        return -1;
    }
    if (payload_rc == FS_OK && fs_delete(path) != FS_OK) {
        if (db_change(name, version[0] ? version : "0", 1) != 0)
            kprintf("cpk-get: package record rollback failed\n");
        else
            kprintf("cpk-get: could not remove package payload; record restored\n");
        return -1;
    }
    kprintf("Removed %s\n", name);
    return 0;
}

void cpk_list_installed(void) {
    uint32_t size;
    uint8_t *data;
    int status = db_read(&data, &size);
    if (status < 0) { kprintf("cpk-get: could not read package database\n"); return; }
    if (!status) { kprintf("no packages installed\n"); return; }
    const char *line = (const char *)data;
    int count = 0;
    while (*line) {
        const char *end = line;
        while (*end && *end != '\n') end++;
        char name[32], version[32];
        if (db_line(line, (uint32_t)(end - line), name, version)) {
            kprintf("  %s %s\n", name, version[0] ? version : "(legacy)");
            count++;
        }
        if (!*end) break;
        line = end + 1;
    }
    if (!count) kprintf("no packages installed\n");
    kfree(data);
}

static int contains_case(const char *text, const char *term) {
    if (!term[0]) return 1;
    for (; *text; text++) {
        const char *a = text, *b = term;
        while (*a && *b) {
            char ca = *a, cb = *b;
            if (ca >= 'A' && ca <= 'Z') ca += 'a' - 'A';
            if (cb >= 'A' && cb <= 'Z') cb += 'a' - 'A';
            if (ca != cb) break;
            a++; b++;
        }
        if (!*b) return 1;
    }
    return 0;
}

static int repository_entry_is_best(int candidate_index, const package_t *candidate) {
    const char *entry;
    uint32_t file_size;
    int index = 0;
    for (int i = 0; fs_nth(i, &entry, &file_size) == 0; i++) {
        if (!ends_cpk(entry)) continue;
        uint32_t size;
        uint8_t *data = read_file(entry, &size);
        if (!data) { index++; continue; }
        package_t other;
        int valid = parse_package(data, size, &other);
        kfree(data);
        if (valid && !strcmp(other.name, candidate->name)) {
            int order = version_compare(other.version, candidate->version);
            if (order > 0 || (order == 0 && index < candidate_index)) return 0;
        }
        index++;
    }
    return 1;
}

void cpk_search(const char *term) {
    if (!term) term = "";
    const char *entry;
    uint32_t file_size;
    int count = 0, index = 0;
    for (int i = 0; fs_nth(i, &entry, &file_size) == 0; i++) {
        if (!ends_cpk(entry)) continue;
        uint32_t size;
        uint8_t *data = read_file(entry, &size);
        if (!data) { index++; continue; }
        package_t pkg;
        if (parse_package(data, size, &pkg) && repository_entry_is_best(index, &pkg) &&
            (contains_case(pkg.name, term) || contains_case(pkg.description, term))) {
            kprintf("  %s %s  (%s)\n", pkg.name, pkg.version, entry);
            count++;
        }
        kfree(data);
        index++;
    }
    kprintf("%d package(s)\n", count);
}

int cpk_repo_count(void) {
    const char *entry;
    uint32_t file_size;
    int count = 0, index = 0;
    for (int i = 0; fs_nth(i, &entry, &file_size) == 0; i++) {
        if (!ends_cpk(entry)) continue;
        uint32_t size;
        uint8_t *data = read_file(entry, &size);
        if (!data) { index++; continue; }
        package_t pkg;
        if (parse_package(data, size, &pkg) && repository_entry_is_best(index, &pkg)) count++;
        kfree(data);
        index++;
    }
    return count;
}

int cpk_repo_info(int index, char *name, int name_size, char *version, int version_size,
                  char *description, int description_size) {
    if (index < 0 || !name || name_size <= 0 || !version || version_size <= 0 ||
        (description && description_size <= 0)) return 0;
    name[0] = version[0] = 0;
    if (description) description[0] = 0;
    const char *entry;
    uint32_t file_size;
    int seen = 0, repo_index = 0;
    for (int i = 0; fs_nth(i, &entry, &file_size) == 0; i++) {
        if (!ends_cpk(entry)) continue;
        uint32_t size;
        uint8_t *data = read_file(entry, &size);
        if (!data) { repo_index++; continue; }
        package_t pkg;
        int valid = parse_package(data, size, &pkg) &&
                    repository_entry_is_best(repo_index, &pkg);
        kfree(data);
        repo_index++;
        if (!valid) continue;
        if (seen++ != index) continue;
        if (strlen(pkg.name) >= (size_t)name_size ||
            strlen(pkg.version) >= (size_t)version_size) return 0;
        memcpy(name, pkg.name, strlen(pkg.name) + 1);
        memcpy(version, pkg.version, strlen(pkg.version) + 1);
        if (description) {
            size_t len = strlen(pkg.description);
            if (len >= (size_t)description_size) len = (size_t)description_size - 1;
            memcpy(description, pkg.description, len);
            description[len] = 0;
        }
        return 1;
    }
    return 0;
}

int cpk_update(void) {
    uint32_t size;
    uint8_t *data;
    int status = db_read(&data, &size);
    if (status < 0) {
        kprintf("cpk-get: could not read package database\n");
        return -1;
    }
    if (!status) {
        kprintf("no packages installed\n");
        return 0;
    }
    int updated = 0, skipped = 0, failed = 0;
    const char *line = (const char *)data;
    while (*line) {
        const char *end = line;
        while (*end && *end != '\n') end++;
        char name[32], version[32];
        if (db_line(line, (uint32_t)(end - line), name, version)) {
            int rc = cpk_update_one(name);
            if (rc < 0) failed++;
            else if (rc == 0) updated++;
            else skipped++;
        }
        if (!*end) break;
        line = end + 1;
    }
    kfree(data);
    kprintf("Update complete: %d updated, %d current, %d failed\n", updated, skipped, failed);
    return failed ? -1 : updated;
}
