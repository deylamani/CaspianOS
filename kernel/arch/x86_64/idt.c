#include <stdint.h>
#include "idt.h"

struct idt_entry {
    uint16_t off_lo; uint16_t sel; uint8_t ist; uint8_t attr;
    uint16_t off_mid; uint32_t off_hi; uint32_t zero;
} __attribute__((packed));
struct idt_ptr { uint16_t limit; uint64_t base; } __attribute__((packed));

static struct idt_entry idt[256];
extern uint64_t isr_stub_table[256];

void idt_init(void) {
    for (int i = 0; i < 256; i++) {
        uint64_t h = isr_stub_table[i];
        idt[i].off_lo = h & 0xFFFF;
        idt[i].sel = 0x08;
        idt[i].ist = (i == 8) ? 1 : 0;        /* double fault runs on its own stack */
        idt[i].attr = 0x8E;                   /* present, ring 0, interrupt gate */
        idt[i].off_mid = (h >> 16) & 0xFFFF;
        idt[i].off_hi = (uint32_t)(h >> 32);
        idt[i].zero = 0;
    }
    struct idt_ptr p = { sizeof(idt) - 1, (uint64_t)idt };
    __asm__ volatile("lidt %0" : : "m"(p));
}
