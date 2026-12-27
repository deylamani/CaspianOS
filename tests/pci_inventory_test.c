#include <assert.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "pci.h"

typedef struct {
    uint8_t bus;
    uint8_t device;
    uint8_t function;
    uint32_t id;
    uint32_t class_revision;
    uint8_t header_type;
} mock_pci_device_t;

static const mock_pci_device_t devices[] = {
    {0, 2, 0, 0x00018086, 0x0D200000, 0},
    {0, 3, 0, 0x000210EC, 0x02000000, 0},
    {0, 4, 0, 0x00031AF4, 0x0C033000, 0},
    {0, 5, 0, 0x00048086, 0x06000000, 0x80},
    {0, 5, 1, 0x000510EC, 0x0D110000, 0},
};

static uint32_t config_address;
static char output[4096];
static size_t output_length;

void mock_outl(uint16_t port, uint32_t value) {
    assert(port == 0xCF8);
    config_address = value;
}

uint32_t mock_inl(uint16_t port) {
    assert(port == 0xCFC);
    if (!(config_address & 0x80000000u)) return 0xFFFFFFFFu;

    uint8_t bus = (config_address >> 16) & 0xFF;
    uint8_t device = (config_address >> 11) & 0x1F;
    uint8_t function = (config_address >> 8) & 0x07;
    uint8_t offset = config_address & 0xFC;
    for (size_t i = 0; i < sizeof(devices) / sizeof(devices[0]); i++) {
        const mock_pci_device_t *entry = &devices[i];
        if (entry->bus != bus || entry->device != device || entry->function != function) continue;
        if (offset == 0x00) return entry->id;
        if (offset == 0x08) return entry->class_revision;
        if (offset == 0x0C) return (uint32_t)entry->header_type << 16;
        return 0;
    }
    return 0xFFFFFFFFu;
}

void kprintf(const char *format, ...) {
    assert(output_length < sizeof(output));
    va_list args;
    va_start(args, format);
    int written = vsnprintf(output + output_length, sizeof(output) - output_length, format, args);
    va_end(args);
    assert(written >= 0 && (size_t)written < sizeof(output) - output_length);
    output_length += (size_t)written;
}

int main(void) {
    pci_list();

    assert(strstr(output, "Wi-Fi 802.11a [0d:20:00]") != NULL);
    assert(strstr(output, "Ethernet [02:00:00]") != NULL);
    assert(strstr(output, "USB xHCI [0c:03:30]") != NULL);
    assert(strstr(output, "Bluetooth [0d:11:00]") != NULL);
    assert(strstr(output, "0:05.1") != NULL);
    assert(strstr(output, "5 PCI device(s)") != NULL);

    puts("PCI inventory tests passed");
    return 0;
}
