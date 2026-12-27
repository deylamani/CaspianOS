#include <stdint.h>
#include "ata.h"
#include "fs.h"
#include "install_storage.h"
#include "seed.h"

int installer_storage_validate(uint32_t *sectors_out)
{
    uint32_t sectors = ata_sector_count();
    if (sectors_out) *sectors_out = sectors;
    if (!sectors) return FS_ERR_NODISK;
    if (sectors < INSTALL_STORAGE_MIN_SECTORS) return FS_ERR_SPACE;
    return FS_OK;
}

int installer_storage_install(void)
{
    int rc = installer_storage_validate(0);
    if (rc) return rc;

    rc = fs_format();
    if (rc) return rc;

    rc = seed_default_fs();
    if (rc) return rc;

    static const char *const required_files[] = {
        "etc/os-release",
        "etc/passwd",
        "etc/shadow",
        "Welcome.txt"
    };
    for (uint32_t i = 0; i < sizeof(required_files) / sizeof(required_files[0]); i++) {
        uint32_t size;
        rc = fs_size(required_files[i], &size);
        if (rc) return rc;
    }

    return ata_flush() == 0 ? FS_OK : FS_ERR_IO;
}
