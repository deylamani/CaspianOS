#include <stdint.h>
#include <stddef.h>
#include "limine.h"
#include "serial.h"
#include "console.h"
#include "gdt.h"
#include "idt.h"
#include "pic.h"
#include "pit.h"
#include "keyboard.h"
#include "interrupts.h"
#include "pmm.h"
#include "heap.h"
#include "selftest.h"
#include "shell.h"
#include "users.h"
#include "gui.h"
#include "ata.h"
#include "fs.h"
#include "version.h"

__attribute__((used, section(".limine_requests")))
static volatile LIMINE_BASE_REVISION(3);

__attribute__((used, section(".limine_requests")))
static volatile struct limine_framebuffer_request fb_request = {
    .id = LIMINE_FRAMEBUFFER_REQUEST, .revision = 0
};
__attribute__((used, section(".limine_requests")))
static volatile struct limine_memmap_request memmap_request = {
    .id = LIMINE_MEMMAP_REQUEST, .revision = 0
};
__attribute__((used, section(".limine_requests")))
static volatile struct limine_hhdm_request hhdm_request = {
    .id = LIMINE_HHDM_REQUEST, .revision = 0
};

__attribute__((used, section(".limine_requests_start")))
static volatile LIMINE_REQUESTS_START_MARKER;
__attribute__((used, section(".limine_requests_end")))
static volatile LIMINE_REQUESTS_END_MARKER;

static void halt(void) { for (;;) __asm__ volatile("hlt"); }
static void timer_irq(void) { pit_tick(); }

static void warn(const char *msg) {
    console_set_fg(COL_WARN); kprintf("%s\n", msg); console_set_fg(COL_FG);
}

void kmain(void) {
    __asm__ volatile("cli; cld" ::: "memory");
    serial_init();
    serial_puts("[CK] Caspian Kernel v" CASPIAN_VERSION " starting\n");

    if (!LIMINE_BASE_REVISION_SUPPORTED) { serial_puts("[CK] FATAL: Limine base revision unsupported\n"); halt(); }
    if (!fb_request.response || fb_request.response->framebuffer_count < 1) { serial_puts("[CK] FATAL: no framebuffer\n"); halt(); }
    struct limine_framebuffer *fb = fb_request.response->framebuffers[0];
    if (fb->bpp != 32) { serial_puts("[CK] FATAL: framebuffer is not 32bpp\n"); halt(); }

    console_init(fb);
    console_set_fg(COL_ACCENT);
    kprintf("CaspianOS v%s\n", CASPIAN_VERSION);
    console_set_fg(COL_FG);
    kprintf("Caspian Kernel - framebuffer %lux%lu\n\n", (uint64_t)fb->width, (uint64_t)fb->height);

    gdt_init();  console_tag(1); kprintf("GDT + TSS loaded\n");
    idt_init();  console_tag(1); kprintf("IDT loaded (256 vectors)\n");

    if (!memmap_request.response || !hhdm_request.response) { console_tag(0); kprintf("Limine memory map / HHDM missing\n"); halt(); }
    if (pmm_init(memmap_request.response, hhdm_request.response->offset) != 0) { console_tag(0); kprintf("PMM init\n"); halt(); }
    console_tag(1);
    kprintf("PMM: %lu MiB usable, %lu MiB free\n", pmm_usable_count() * 4 / 1024, pmm_free_count() * 4 / 1024);
    if (heap_init(1024) != 0) { console_tag(0); kprintf("heap init\n"); halt(); }
    console_tag(1); kprintf("Kernel heap: 4 MiB (fixed size)\n");
    memory_selftest();

    pic_init();  console_tag(1); kprintf("PIC remapped to vectors 0x20-0x2F\n");
    pit_init(100);
    irq_register(0, timer_irq); console_tag(1); kprintf("PIT timer at 100 Hz\n");
    keyboard_init();            console_tag(1); kprintf("PS/2 keyboard\n");

    if (ata_init() == 0) {
        console_tag(1); kprintf("Disk: %s (%lu MiB)\n", ata_model(), (uint64_t)ata_sector_count() / 2048);
        int rc = fs_mount();
        if (rc == FS_OK) { console_tag(1); kprintf("CaspianFS mounted\n"); }
        else warn("No CaspianFS on this disk - run 'format yes' to create one.");
    } else warn("No disk detected - files will not persist.");

    kprintf("\nType 'help' for a list of commands.\n\n");

    __asm__ volatile("sti");
    gui_main();
}
