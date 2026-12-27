/* CaspianFS v1: flat namespace, contiguous files, 128 files max.
   Layout: sector 0 superblock, sectors 1-16 directory, rest data.
   The free-space map is rebuilt in memory from the directory at mount. */
#include <stdint.h>
#include <stddef.h>
#include "fs.h"
#include "ata.h"
#include "heap.h"
#include "kstring.h"

#define SECTOR      512
#define DIR_START   1
#define DIR_SECTORS 16
#define DATA_START  17
#define NAME_MAX    31

struct superblock { char magic[8]; uint32_t version, total_sectors, dir_start, dir_sectors, data_start; };
struct fs_entry { char name[32]; uint32_t size, start, sectors, used; uint8_t pad[16]; };
_Static_assert(sizeof(struct fs_entry) == 64, "fs_entry must be 64 bytes");
#define MAX_FILES ((int)(DIR_SECTORS * SECTOR / sizeof(struct fs_entry)))

static struct fs_entry *dir;
static uint8_t *bmp;
static uint32_t total, data_sectors;
static int mounted;

static int  bget(uint32_t i) { return (bmp[i >> 3] >> (i & 7)) & 1; }
static void bset(uint32_t i) { bmp[i >> 3] |= (uint8_t)(1u << (i & 7)); }
static void bclr(uint32_t i) { bmp[i >> 3] &= (uint8_t)~(1u << (i & 7)); }
static void mark(uint32_t start, uint32_t n, int v) {
    for (uint32_t k = 0; k < n; k++) { if (v) bset(start - DATA_START + k); else bclr(start - DATA_START + k); }
}
static uint32_t alloc_run(uint32_t n) {            /* absolute LBA, or 0 on failure */
    uint32_t run = 0;
    for (uint32_t i = 0; i < data_sectors; i++) {
        if (bget(i)) run = 0;
        else if (++run == n) {
            uint32_t s = i - n + 1;
            for (uint32_t k = 0; k < n; k++) bset(s + k);
            return DATA_START + s;
        }
    }
    return 0;
}

static int valid_name(const char *name)
{
    if (!name || !name[0] || name[0] == '/')
        return 0;

    /* The on-disk name field is exactly 32 bytes including its NUL. */
    size_t len = strlen(name);
    if (len > NAME_MAX || name[len - 1] == '/')
        return 0;

    /* Permit logical paths, but reject traversal and empty components. */
    const char *part = name;
    for (const char *p = name; ; p++) {
        if (*p == '/' || *p == 0) {
            size_t n = (size_t)(p - part);
            if (n == 0 || (n == 1 && part[0] == '.') ||
                (n == 2 && part[0] == '.' && part[1] == '.'))
                return 0;
            if (*p == 0) break;
            part = p + 1;
        } else if ((unsigned char)*p < 0x20 || *p == ':') {
            return 0;
        }
    }
    return 1;
}
static int find(const char *name) {
    for (int i = 0; i < MAX_FILES; i++) if (dir[i].used && !strcmp(dir[i].name, name)) return i;
    return -1;
}
static int dir_flush(uint32_t slot)
{
    if (slot >= MAX_FILES)
        return -1;

    /* Directory table is DIR_SECTORS sectors of SECTOR bytes each.
       Each entry occupies sizeof(struct fs_entry) bytes.  Map the
       slot index to the correct on-disk sector and byte offset. */
    uint32_t entry_size = (uint32_t)sizeof(struct fs_entry);
    uint32_t byte_off   = slot * entry_size;
    uint32_t sector_off = byte_off / SECTOR;
    uint32_t in_sector  = byte_off % SECTOR;

    if (sector_off >= DIR_SECTORS)
        return -1;

    /* Read-modify-write the sector so neighbouring entries survive. */
    uint8_t buf[SECTOR];
    if (ata_read(DIR_START + sector_off, 1, buf) != 0)
        return -1;

    if (in_sector + entry_size > SECTOR) {
        /* Entry straddles a sector boundary: write two sectors. */
        uint32_t first = SECTOR - in_sector;
        memcpy(buf + in_sector, (uint8_t *)dir + byte_off, first);
        if (ata_write(DIR_START + sector_off, 1, buf) != 0)
            return -1;

        uint8_t buf2[SECTOR];
        if (ata_read(DIR_START + sector_off + 1, 1, buf2) != 0)
            return -1;
        memcpy(buf2, (uint8_t *)dir + byte_off + first, entry_size - first);
        if (ata_write(DIR_START + sector_off + 1, 1, buf2) != 0)
            return -1;
    } else {
        memcpy(buf + in_sector, (uint8_t *)dir + byte_off, entry_size);
        if (ata_write(DIR_START + sector_off, 1, buf) != 0)
            return -1;
    }

    return 0;
}

int fs_mounted(void) { return mounted; }

int fs_mount(void) {
    mounted = 0;
    if (!ata_sector_count()) return FS_ERR_NODISK;
    uint8_t sec[SECTOR] __attribute__((aligned(8)));
    if (ata_read(0, 1, sec)) return FS_ERR_NODISK;
    struct superblock *sb = (struct superblock *)sec;
    if (memcmp(sb->magic, "CASPFS01", 8) || sb->version != 1 || sb->dir_start != DIR_START ||
        sb->dir_sectors != DIR_SECTORS || sb->data_start != DATA_START ||
        sb->total_sectors > ata_sector_count() || sb->total_sectors <= DATA_START)
        return FS_ERR_NOFS;
    total = sb->total_sectors;
    data_sectors = total - DATA_START;
    if (dir) kfree(dir);
    if (bmp) kfree(bmp);
    dir = kmalloc(DIR_SECTORS * SECTOR);
    bmp = kmalloc((data_sectors + 7) / 8);
    if (!dir || !bmp) {
        if (dir) kfree(dir);
        if (bmp) kfree(bmp);
        dir = NULL;
        bmp = NULL;
        return FS_ERR_SPACE;
    }
    memset(bmp, 0, (data_sectors + 7) / 8);
    if (ata_read(DIR_START, DIR_SECTORS, dir)) {
        kfree(dir); kfree(bmp); dir = NULL; bmp = NULL;
        return FS_ERR_IO;
    }
    for (int i = 0; i < MAX_FILES; i++) {
        struct fs_entry *e = &dir[i];
        if (!e->used) continue;
        /*
         * Empty files have no data extent.  They still need to survive a
         * remount so the Files app can create empty documents and the
         * zero-byte .keep entries can materialize virtual directories.
         */
        if (!e->sectors) {
            if (e->size != 0 || e->start != 0 || e->name[NAME_MAX] != 0 ||
                !valid_name(e->name)) {
                e->used = 0;
            }
            continue;
        }
        if (e->start < DATA_START || e->start >= total ||
            e->sectors > total - e->start || e->size > FS_MAX_FILE ||
            e->sectors != (e->size + SECTOR - 1) / SECTOR ||
            e->name[NAME_MAX] != 0 || !valid_name(e->name)) {
            e->used = 0; /* Ignore malformed on-disk directory entries. */
            continue;
        }
        uint32_t first = e->start - DATA_START;
        int overlaps = 0;
        for (uint32_t k = 0; k < e->sectors; k++) {
            if (bget(first + k)) { overlaps = 1; break; }
        }
        if (overlaps) {
            e->used = 0; /* Do not mount two files claiming the same sectors. */
            continue;
        }
        mark(e->start, e->sectors, 1);
    }
    mounted = 1;
    return FS_OK;
}

int fs_format(void) {
    /* A failed format must never leave the old in-memory mount usable. */
    mounted = 0;
    uint32_t n = ata_sector_count();
    if (!n) return FS_ERR_NODISK;
    if (n < FS_MIN_FORMAT_SECTORS) return FS_ERR_SPACE;
    uint8_t sec[SECTOR] __attribute__((aligned(8)));
    memset(sec, 0, SECTOR);
    struct superblock *sb = (struct superblock *)sec;
    memcpy(sb->magic, "CASPFS01", 8);
    sb->version = 1; sb->total_sectors = n; sb->dir_start = DIR_START;
    sb->dir_sectors = DIR_SECTORS; sb->data_start = DATA_START;
    if (ata_write(0, 1, sec)) return FS_ERR_IO;
    memset(sec, 0, SECTOR);
    for (int i = 0; i < DIR_SECTORS; i++) if (ata_write(DIR_START + i, 1, sec)) return FS_ERR_IO;
    int rc = fs_mount();
    return rc == FS_OK ? FS_OK : FS_ERR_IO;
}

int fs_write(const char *name, const void *data, uint32_t size) {
    if (!mounted) return FS_ERR_NOFS;
    if (!valid_name(name)) return FS_ERR_BADNAME;
    if (size > FS_MAX_FILE) return FS_ERR_TOOBIG;
    if (size && !data) return FS_ERR_IO;
    int idx = find(name), slot = idx;
    if (idx < 0) {
        for (int i = 0; i < MAX_FILES; i++) if (!dir[i].used) { slot = i; break; }
        if (slot < 0) return FS_ERR_FULL;
    }
    uint32_t n = (size + SECTOR - 1) / SECTOR, start = 0;
    if (n) {                                       /* copy-on-write: new extent first, old one freed last */
        start = alloc_run(n);
        if (!start) return FS_ERR_SPACE;
        const uint8_t *src = data;
        uint8_t tmp[SECTOR];
        for (uint32_t i = 0; i < n; i++) {
            int rc;
            if (i == n - 1 && (size % SECTOR)) {
                memset(tmp, 0, SECTOR); memcpy(tmp, src + (size_t)i * SECTOR, size % SECTOR);
                rc = ata_write(start + i, 1, tmp);
            } else rc = ata_write(start + i, 1, src + (size_t)i * SECTOR);
            if (rc) { mark(start, n, 0); return FS_ERR_IO; }
        }
    }
    struct fs_entry *e = &dir[slot];
    struct fs_entry saved = *e;
    memset(e, 0, sizeof *e);
    memcpy(e->name, name, strlen(name));
    e->size = size; e->start = start; e->sectors = n; e->used = 1;
    if (dir_flush(slot)) { *e = saved; if (n) mark(start, n, 0); return FS_ERR_IO; }
    if (idx >= 0 && saved.sectors) mark(saved.start, saved.sectors, 0);
    return FS_OK;
}

int fs_size(const char *name, uint32_t *size_out) {
    if (!mounted) return FS_ERR_NOFS;
    if (!name || !size_out) return FS_ERR_BADNAME;
    int i = find(name);
    if (i < 0) return FS_ERR_NOTFOUND;
    *size_out = dir[i].size;
    return FS_OK;
}

int fs_read(const char *name, void *buf, uint32_t max, uint32_t *size_out) {
    if (!mounted) return FS_ERR_NOFS;
    if (!name || (max && !buf)) return FS_ERR_BADNAME;
    int i = find(name);
    if (i < 0) return FS_ERR_NOTFOUND;
    struct fs_entry *e = &dir[i];
    if (e->size > max) return FS_ERR_TOOBIG;
    uint8_t *dst = buf, tmp[SECTOR];
    for (uint32_t k = 0; k < e->sectors; k++) {
        if (k == e->sectors - 1 && (e->size % SECTOR)) {
            if (ata_read(e->start + k, 1, tmp)) return FS_ERR_IO;
            memcpy(dst + (size_t)k * SECTOR, tmp, e->size % SECTOR);
        } else if (ata_read(e->start + k, 1, dst + (size_t)k * SECTOR)) return FS_ERR_IO;
    }
    if (size_out) *size_out = e->size;
    return FS_OK;
}

int fs_delete(const char *name) {
    if (!mounted) return FS_ERR_NOFS;
    int i = find(name);
    if (i < 0) return FS_ERR_NOTFOUND;
    struct fs_entry saved = dir[i];
    memset(&dir[i], 0, sizeof(struct fs_entry));
    if (dir_flush(i)) { dir[i] = saved; return FS_ERR_IO; }
    if (saved.sectors) mark(saved.start, saved.sectors, 0);
    return FS_OK;
}

int fs_rename(const char *from, const char *to) {
    if (!mounted) return FS_ERR_NOFS;
    if (!valid_name(from) || !valid_name(to)) return FS_ERR_BADNAME;
    int i = find(from);
    if (i < 0) return FS_ERR_NOTFOUND;
    if (find(to) >= 0) return FS_ERR_EXISTS;
    struct fs_entry saved = dir[i];
    memset(dir[i].name, 0, sizeof dir[i].name);
    memcpy(dir[i].name, to, strlen(to));
    if (dir_flush(i)) { dir[i] = saved; return FS_ERR_IO; }
    return FS_OK;
}

int fs_nth(int n, const char **name, uint32_t *size) {
    if (!mounted || n < 0 || !name || !size) return -1;
    for (int i = 0; i < MAX_FILES; i++) {
        if (!dir[i].used) continue;
        if (n-- == 0) { *name = dir[i].name; *size = dir[i].size; return 0; }
    }
    return -1;
}

void fs_stats(uint32_t *files, uint32_t *ds, uint32_t *fr) {
    uint32_t f = 0, free_s = 0;
    for (int i = 0; i < MAX_FILES; i++) if (dir[i].used) f++;
    for (uint32_t i = 0; i < data_sectors; i++) if (!bget(i)) free_s++;
    if (files) *files = f;
    if (ds) *ds = data_sectors;
    if (fr) *fr = free_s;
}

const char *fs_strerror(int rc) {
    switch (rc) {
    case FS_OK:            return "ok";
    case FS_ERR_NODISK:    return "no disk detected";
    case FS_ERR_NOFS:      return "no filesystem mounted (disk missing or unformatted - try 'format yes')";
    case FS_ERR_NOTFOUND:  return "file not found";
    case FS_ERR_FULL:      return "directory full (128 files max)";
    case FS_ERR_SPACE:     return "not enough contiguous free space";
    case FS_ERR_IO:        return "disk I/O error";
    case FS_ERR_BADNAME:   return "bad CaspianFS path (1-31 chars, no empty, '.' or '..' components)";
    case FS_ERR_TOOBIG:    return "file too large (max 1 MiB)";
    case FS_ERR_EXISTS:    return "destination already exists";
    default:               return "unknown error";
    }
}
