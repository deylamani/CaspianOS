#include <stdint.h>
#include "interrupts.h"
#include "console.h"

static const char *names[32] = {
    "Divide Error", "Debug", "NMI", "Breakpoint", "Overflow", "Bound Range Exceeded",
    "Invalid Opcode", "Device Not Available", "Double Fault", "Coprocessor Segment Overrun",
    "Invalid TSS", "Segment Not Present", "Stack-Segment Fault", "General Protection Fault",
    "Page Fault", "Reserved", "x87 Floating-Point", "Alignment Check", "Machine Check",
    "SIMD Floating-Point", "Virtualization", "Control Protection", "Reserved", "Reserved",
    "Reserved", "Reserved", "Reserved", "Reserved", "Hypervisor Injection", "VMM Communication",
    "Security Exception", "Reserved"
};

void panic_exception(struct regs *r) {
    __asm__ volatile("cli");
    uint64_t cr2; __asm__ volatile("mov %%cr2, %0" : "=r"(cr2));
    console_set_putc_sink(0);      /* never print the panic into a terminal window */
    console_reset_clip();
    console_set_colors(0xFFFFFF, 0x7A1020);
    console_clear();
    kprintf("*** CASPIAN KERNEL PANIC ***\n\n");
    kprintf("Exception %lu: %s   error code: %lx\n\n", r->int_no, names[r->int_no & 31], r->err);
    kprintf("RIP=%016lx  CS=%lx  RFLAGS=%lx\n", r->rip, r->cs, r->rflags);
    /* These exceptions currently originate in ring 0. The CPU does not
       push RSP/SS for same-privilege interrupts, so derive the resume RSP
       from the end of the three-word hardware frame instead of reading
       beyond the saved frame. */
    uint64_t frame_rsp = (uint64_t)&r->rflags + sizeof(r->rflags);
    kprintf("RSP=%016lx  SS=kernel  CR2=%016lx\n\n", frame_rsp, cr2);
    kprintf("RAX=%016lx RBX=%016lx\nRCX=%016lx RDX=%016lx\n", r->rax, r->rbx, r->rcx, r->rdx);
    kprintf("RSI=%016lx RDI=%016lx\nRBP=%016lx R8 =%016lx\n", r->rsi, r->rdi, r->rbp, r->r8);
    kprintf("\nSystem halted.\n");
    console_present_all();         /* copy the back buffer to the screen */
    for (;;) __asm__ volatile("hlt");
}
