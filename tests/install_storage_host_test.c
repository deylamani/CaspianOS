#include <assert.h>
#include <stdint.h>
#include "fs.h"
#include "install_storage.h"

static uint32_t sectors;
static int format_result;
static int seed_result;
static int flush_result;
static int missing_file;
static int format_calls;
static int seed_calls;
static int size_calls;
static int flush_calls;

uint32_t ata_sector_count(void) { return sectors; }
int ata_flush(void) { flush_calls++; return flush_result; }
int fs_format(void) { format_calls++; return format_result; }
int seed_default_fs(void) { seed_calls++; return seed_result; }
int fs_size(const char *name, uint32_t *size_out)
{
    (void)name;
    size_calls++;
    if (size_calls == missing_file) return FS_ERR_NOTFOUND;
    if (size_out) *size_out = 1;
    return FS_OK;
}

static void reset(void)
{
    sectors = INSTALL_STORAGE_MIN_SECTORS;
    format_result = FS_OK;
    seed_result = FS_OK;
    flush_result = 0;
    missing_file = 0;
    format_calls = seed_calls = size_calls = flush_calls = 0;
}

int main(void)
{
    uint32_t reported_sectors = 123;
    reset();
    sectors = 0;
    assert(installer_storage_validate(&reported_sectors) == FS_ERR_NODISK);
    assert(reported_sectors == 0 && format_calls == 0);

    reset();
    sectors = INSTALL_STORAGE_MIN_SECTORS - 1;
    assert(installer_storage_validate(&reported_sectors) == FS_ERR_SPACE);
    assert(reported_sectors == sectors && format_calls == 0);

    reset();
    format_result = FS_ERR_IO;
    assert(installer_storage_install() == FS_ERR_IO);
    assert(format_calls == 1 && seed_calls == 0 && flush_calls == 0);

    reset();
    seed_result = FS_ERR_SPACE;
    assert(installer_storage_install() == FS_ERR_SPACE);
    assert(format_calls == 1 && seed_calls == 1 && size_calls == 0);

    reset();
    missing_file = 3;
    assert(installer_storage_install() == FS_ERR_NOTFOUND);
    assert(size_calls == 3 && flush_calls == 0);

    reset();
    flush_result = -1;
    assert(installer_storage_install() == FS_ERR_IO);
    assert(size_calls == 4 && flush_calls == 1);

    reset();
    assert(installer_storage_install() == FS_OK);
    assert(format_calls == 1 && seed_calls == 1 && size_calls == 4 && flush_calls == 1);
    return 0;
}
