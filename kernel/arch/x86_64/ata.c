#include <stdint.h>
#include "io.h"
#include "ata.h"

#define P_DATA  0x1F0
#define P_COUNT 0x1F2
#define P_LBA0  0x1F3
#define P_LBA1  0x1F4
#define P_LBA2  0x1F5
#define P_DRIVE 0x1F6
#define P_CMD   0x1F7      /* status when read, command when written */
#define P_CTRL  0x3F6

static char model[41];
static uint32_t sectors;
static int present;

static void delay400(void) { for (int i = 0; i < 4; i++) (void)inb(P_CTRL); }

static int wait_ready(void) {
    for (uint32_t i = 0; i < 4000000; i++) {
        uint8_t s = inb(P_CMD);
        if (s == 0 || s == 0xFF) return -1;
        if (s & 0x80) continue;
        if (s & 0x21) return -1;
        return 0;
    }
    return -1;
}
static int wait_drq(void) {
    for (uint32_t i = 0; i < 4000000; i++) {
        uint8_t s = inb(P_CMD);
        if (s == 0 || s == 0xFF) return -1;
        if (s & 0x80) continue;
        if (s & 0x21) return -1;          /* ERR or DF */
        if (s & 0x08) return 0;           /* DRQ */
    }
    return -1;
}

int ata_init(void) {
    present = 0; sectors = 0;
    outb(P_CTRL, 0x02);                   /* disable device interrupts, we poll */
    outb(P_DRIVE, 0xA0); delay400();      /* select primary master */
    if (inb(P_CMD) == 0xFF) return -1;    /* floating bus: no controller */
    outb(P_COUNT, 0); outb(P_LBA0, 0); outb(P_LBA1, 0); outb(P_LBA2, 0);
    outb(P_CMD, 0xEC);                    /* IDENTIFY */
    if (inb(P_CMD) == 0) return -1;       /* no device */
    if (wait_ready()) return -1;
    if (inb(P_LBA1) || inb(P_LBA2)) return -1;   /* ATAPI/SATA signature: not plain ATA */
    if (wait_drq()) return -1;
    uint16_t id[256];
    insw(P_DATA, id, 256);
    sectors = (uint32_t)id[60] | ((uint32_t)id[61] << 16);
    for (int i = 0; i < 20; i++) { model[2 * i] = (char)(id[27 + i] >> 8); model[2 * i + 1] = (char)(id[27 + i] & 0xFF); }
    model[40] = 0;
    for (int i = 39; i >= 0 && model[i] == ' '; i--) model[i] = 0;
    /* This driver uses ATA LBA28 commands (maximum 2^28 sectors). */
    if (sectors > 0x10000000u) sectors = 0x10000000u;
    present = sectors != 0;
    return present ? 0 : -1;
}

const char *ata_model(void) { return model; }
uint32_t ata_sector_count(void) { return present ? sectors : 0; }

int ata_read(uint32_t lba, uint32_t count, void *buf) {
    if (!present || lba >= sectors || count > sectors - lba ||
        lba > 0x0FFFFFFFu || count > 0x10000000u - lba || !buf) return -1;
    uint8_t *p = buf;
    for (uint32_t i = 0; i < count; i++) {
        uint32_t l = lba + i;
        if (wait_ready()) return -1;
        outb(P_DRIVE, 0xE0 | ((l >> 24) & 0x0F));
        delay400();
        outb(P_COUNT, 1); outb(P_LBA0, l & 0xFF); outb(P_LBA1, (l >> 8) & 0xFF); outb(P_LBA2, (l >> 16) & 0xFF);
        outb(P_CMD, 0x20);
        delay400();
        if (wait_drq()) return -1;
        insw(P_DATA, p, 256); p += 512;
    }
    return 0;
}

int ata_write(uint32_t lba, uint32_t count, const void *buf) {
    if (!present || lba >= sectors || count > sectors - lba ||
        lba > 0x0FFFFFFFu || count > 0x10000000u - lba || !buf) return -1;
    const uint8_t *p = buf;
    for (uint32_t i = 0; i < count; i++) {
        uint32_t l = lba + i;
        if (wait_ready()) return -1;
        outb(P_DRIVE, 0xE0 | ((l >> 24) & 0x0F));
        delay400();
        outb(P_COUNT, 1); outb(P_LBA0, l & 0xFF); outb(P_LBA1, (l >> 8) & 0xFF); outb(P_LBA2, (l >> 16) & 0xFF);
        outb(P_CMD, 0x30);
        delay400();
        if (wait_drq()) return -1;
        outsw(P_DATA, p, 256); p += 512;
    }
    if (wait_ready()) return -1;
    outb(P_CMD, 0xE7);                    /* flush write cache */
    return wait_ready();
}

int ata_flush(void) {
    if (!present) return -1;
    if (wait_ready()) return -1;
    /* ATA FLUSH CACHE (0xE7): tells the device to commit its write cache. */
    outb(0x1F6, 0xE0);              /* master drive, LBA */
    delay400();
    outb(0x1F7, 0xE7);              /* FLUSH CACHE command */
    return wait_ready();
}
