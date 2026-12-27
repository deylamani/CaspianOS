#include <stdint.h>
#include "gdt.h"

struct gdt_ptr { uint16_t limit; uint64_t base; } __attribute__((packed));
struct tss {
    uint32_t r0; uint64_t rsp[3]; uint64_t r1; uint64_t ist[7]; uint64_t r2; uint16_t r3; uint16_t iomap;
} __attribute__((packed));

static uint64_t gdt[5];                       /* null, kcode, kdata, TSS(2 slots) */
static struct tss tss;
static uint8_t df_stack[16384] __attribute__((aligned(16)));
extern void gdt_flush(struct gdt_ptr *p);

void gdt_init(void) {
    gdt[0] = 0;
    gdt[1] = 0x00AF9A000000FFFFULL;           /* 0x08 kernel code, 64-bit */
    gdt[2] = 0x00CF92000000FFFFULL;           /* 0x10 kernel data */
    tss.ist[0] = (uint64_t)df_stack + sizeof(df_stack);   /* IST1: double-fault stack */
    tss.iomap = sizeof(tss);
    uint64_t base = (uint64_t)&tss, limit = sizeof(tss) - 1;
    gdt[3] = (limit & 0xFFFF) | ((base & 0xFFFFFF) << 16) | (0x89ULL << 40)
           | (((limit >> 16) & 0xF) << 48) | (((base >> 24) & 0xFF) << 56);
    gdt[4] = base >> 32;                      /* 0x18 TSS */
    struct gdt_ptr p = { sizeof(gdt) - 1, (uint64_t)gdt };
    gdt_flush(&p);
}
