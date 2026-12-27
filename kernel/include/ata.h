#pragma once
#include <stdint.h>
int ata_init(void);                         /* 0 = primary-master ATA disk found */
const char *ata_model(void);
uint32_t ata_sector_count(void);            /* 0 if no disk */
int ata_read(uint32_t lba, uint32_t count, void *buf);
int ata_write(uint32_t lba, uint32_t count, const void *buf);
int ata_flush(void);
