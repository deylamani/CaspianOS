#pragma once
#include <stdint.h>
struct regs {
    uint64_t r15, r14, r13, r12, r11, r10, r9, r8, rbp, rdi, rsi, rdx, rcx, rbx, rax;
    uint64_t int_no, err;
    uint64_t rip, cs, rflags, rsp, ss;
};
typedef void (*irq_handler_t)(void);
void irq_register(int irq, irq_handler_t fn);
void panic_exception(struct regs *r);
