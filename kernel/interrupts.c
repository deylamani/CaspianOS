#include <stdint.h>
#include "interrupts.h"
#include "pic.h"

static irq_handler_t handlers[16];

void irq_register(int irq, irq_handler_t fn) {
    if (irq < 0 || irq >= 16) return;
    handlers[irq] = fn;
    if (fn) pic_unmask(irq);
}

void isr_handler(struct regs *r) {
    if (r->int_no < 32) { panic_exception(r); return; }
    if (r->int_no < 48) {
        int irq = (int)r->int_no - 32;
        if (handlers[irq]) handlers[irq]();
        pic_eoi(irq);
    }
}
