#include "io.h"
#include "pic.h"
static void io_wait(void) { outb(0x80, 0); }
void pic_init(void) {
    outb(0x20, 0x11); io_wait(); outb(0xA0, 0x11); io_wait();
    outb(0x21, 0x20); io_wait(); outb(0xA1, 0x28); io_wait();   /* IRQs -> vectors 0x20..0x2F */
    outb(0x21, 0x04); io_wait(); outb(0xA1, 0x02); io_wait();
    outb(0x21, 0x01); io_wait(); outb(0xA1, 0x01); io_wait();
    outb(0x21, 0xFF); outb(0xA1, 0xFF);                         /* mask everything */
}
void pic_unmask(int irq) {
    if (irq < 0 || irq >= 16) return;
    uint16_t port = irq < 8 ? 0x21 : 0xA1;
    outb(port, inb(port) & ~(1 << (irq & 7)));
    if (irq >= 8) outb(0x21, inb(0x21) & ~(1 << 2));
}
int pic_mask(int irq) {
    if (irq < 0 || irq >= 16) return -1;
    uint16_t port = irq < 8 ? 0x21 : 0xA1;
    uint8_t bit = (uint8_t)(1 << (irq & 7));
    uint8_t mask = inb(port);
    outb(port, mask | bit);
    return (mask & bit) != 0;
}
void pic_eoi(int irq) {
    if (irq >= 8) outb(0xA0, 0x20);
    outb(0x20, 0x20);
}
