#pragma once

#include <stdint.h>
#include "fs.h"

#define INSTALL_STORAGE_MIN_SECTORS FS_MIN_FORMAT_SECTORS

/* Validates the only supported target: the detected primary-master ATA disk. */
int installer_storage_validate(uint32_t *sectors_out);

/* Formats the whole target as CaspianFS and verifies the seeded system files. */
int installer_storage_install(void);
