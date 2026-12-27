#include "io.h"
#include "serial.h"
#define COM1 0x3F8
static int serial_online = 1;

void serial_init(void) {
    serial_online = 1;
    outb(COM1 + 1, 0x00); outb(COM1 + 3, 0x80);
    outb(COM1 + 0, 0x03); outb(COM1 + 1, 0x00);
    outb(COM1 + 3, 0x03); outb(COM1 + 2, 0xC7);
    outb(COM1 + 4, 0x0B);
}
static void serial_putc(char c) {
    if (!serial_online) return;
    for (uint32_t i = 0; i < 100000; i++) {
        if (inb(COM1 + 5) & 0x20) {
            outb(COM1, (uint8_t)c);
            return;
        }
    }
    serial_online = 0;
}
void serial_puts(const char *s) {
    for (; *s; s++) { if (*s == '\n') serial_putc('\r'); serial_putc(*s); }
}
