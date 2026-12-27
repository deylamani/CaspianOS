#include <stdint.h>
#include "io.h"
#include "pci.h"
#include "console.h"

static uint32_t cfg_read(uint8_t b, uint8_t d, uint8_t f, uint8_t off) {
    outl(0xCF8, 0x80000000u | ((uint32_t)b << 16) | ((uint32_t)d << 11) | ((uint32_t)f << 8) | (off & 0xFC));
    return inl(0xCFC);
}

static const char *vendor_name(uint16_t v) {
    switch (v) {
    case 0x8086: return "Intel";   case 0x10DE: return "NVIDIA";  case 0x1002: return "AMD/ATI";
    case 0x14E4: return "Broadcom"; case 0x10EC: return "Realtek"; case 0x106B: return "Apple";
    case 0x1234: return "QEMU/Bochs"; case 0x1AF4: return "Virtio"; case 0x1B36: return "Red Hat/QEMU";
    default: return "?";
    }
}

static const char *class_name(uint8_t c, uint8_t s, uint8_t p) {
    switch (c) {
    case 0x00: return "Legacy";
    case 0x01: return s == 0x06 ? "SATA" : s == 0x08 ? "NVMe" : s == 0x01 ? "IDE" : "Storage";
    case 0x02: return s == 0x00 ? "Ethernet" : s == 0x80 ? "Network (other)" : "Network";
    case 0x03: return "Display";
    case 0x04: return "Multimedia";
    case 0x05: return "Memory";
    case 0x06: return s == 0 ? "Host bridge" : s == 1 ? "ISA bridge" : s == 4 ? "PCI bridge" : "Bridge";
    case 0x07: return "Comms";
    case 0x08: return "System";
    case 0x09: return "Input";
    case 0x0C:
        if (s == 3) {
            switch (p) {
            case 0x00: return "USB UHCI";
            case 0x10: return "USB OHCI";
            case 0x20: return "USB EHCI";
            case 0x30: return "USB xHCI";
            default: return "USB controller";
            }
        }
        return s == 5 ? "SMBus" : "Serial bus";
    case 0x0D:
        if (s == 0x10) return "RF controller";
        if (s == 0x11) return "Bluetooth";
        if (s == 0x12) return "Broadband";
        if (s == 0x20) return "Wi-Fi 802.11a";
        if (s == 0x21) return "Wi-Fi 802.11b";
        return "Wireless (other)";
    default:   return "Other";
    }
}

void pci_list(void) {
    int n = 0;
    for (int b = 0; b < 256; b++)
        for (int d = 0; d < 32; d++) {
            if ((cfg_read(b, d, 0, 0) & 0xFFFF) == 0xFFFF) continue;
            int nf = ((cfg_read(b, d, 0, 0x0C) >> 16) & 0x80) ? 8 : 1;
            for (int f = 0; f < nf; f++) {
                uint32_t id = cfg_read(b, d, f, 0);
                if ((id & 0xFFFF) == 0xFFFF) continue;
                uint32_t cl = cfg_read(b, d, f, 0x08);
                uint8_t class_code = cl >> 24;
                uint8_t subclass = cl >> 16;
                uint8_t prog_if = cl >> 8;
                kprintf("%02x:%02x.%x  %04x:%04x  %s [%02x:%02x:%02x], %s\n",
                        b, d, f, id & 0xFFFF, id >> 16,
                        class_name(class_code, subclass, prog_if), class_code, subclass,
                        prog_if, vendor_name(id & 0xFFFF));
                n++;
            }
        }
    kprintf("%d PCI device(s)\n", n);
}
