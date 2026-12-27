#include <stdint.h>
#include <stddef.h>
#include "limine.h"
#include "pmm.h"
#include "kstring.h"

static uint8_t *bitmap;
static uint64_t hhdm, total_pages, free_pages, usable_pages, hint = 256;

static inline void set_bit(uint64_t i)   { bitmap[i >> 3] |= (uint8_t)(1u << (i & 7)); }
static inline void clear_bit(uint64_t i) { bitmap[i >> 3] &= (uint8_t)~(1u << (i & 7)); }
static inline int  test_bit(uint64_t i)  { return (bitmap[i >> 3] >> (i & 7)) & 1; }

void *phys_to_virt(uint64_t p) { return (void *)(p + hhdm); }
uint64_t pmm_free_count(void)   { return free_pages; }
uint64_t pmm_usable_count(void) { return usable_pages; }

int pmm_init(struct limine_memmap_response *m, uint64_t hhdm_off) {
    hhdm = hhdm_off;
    uint64_t max = 0;
    for (uint64_t i = 0; i < m->entry_count; i++) {
        struct limine_memmap_entry *e = m->entries[i];
        if (e->type != LIMINE_MEMMAP_USABLE) continue;
        if (e->base + e->length > max) max = e->base + e->length;
        usable_pages += e->length / PAGE_SIZE;
    }
    total_pages = max / PAGE_SIZE;
    uint64_t bm_pages = ((total_pages + 7) / 8 + PAGE_SIZE - 1) / PAGE_SIZE;

    uint64_t bm_phys = 0;
    for (uint64_t i = 0; i < m->entry_count; i++) {
        struct limine_memmap_entry *e = m->entries[i];
        if (e->type == LIMINE_MEMMAP_USABLE && e->base >= 0x100000 && e->length >= bm_pages * PAGE_SIZE) {
            bm_phys = e->base; break;
        }
    }
    if (!bm_phys) return -1;

    bitmap = phys_to_virt(bm_phys);
    memset(bitmap, 0xFF, bm_pages * PAGE_SIZE);              /* everything used by default */
    for (uint64_t i = 0; i < m->entry_count; i++) {
        struct limine_memmap_entry *e = m->entries[i];
        if (e->type != LIMINE_MEMMAP_USABLE) continue;
        for (uint64_t p = e->base; p < e->base + e->length; p += PAGE_SIZE)
            if (p >= 0x100000) { clear_bit(p / PAGE_SIZE); free_pages++; }   /* low 1 MiB stays reserved */
    }
    for (uint64_t k = 0; k < bm_pages; k++) {                /* the bitmap itself */
        uint64_t idx = bm_phys / PAGE_SIZE + k;
        if (!test_bit(idx)) { set_bit(idx); free_pages--; }
    }
    return 0;
}

static int64_t find_run(uint64_t from, uint64_t to, size_t n) {
    uint64_t run = 0;
    for (uint64_t i = from; i < to; i++) {
        if (test_bit(i)) run = 0;
        else if (++run == n) return (int64_t)(i - n + 1);
    }
    return -1;
}

uint64_t pmm_alloc_pages(size_t n) {
    if (!n || n > free_pages) return 0;
    int64_t s = find_run(hint, total_pages, n);
    if (s < 0) s = find_run(256, total_pages, n);
    if (s < 0) return 0;
    for (size_t k = 0; k < n; k++) set_bit((uint64_t)s + k);
    free_pages -= n;
    hint = (uint64_t)s + n;
    return (uint64_t)s * PAGE_SIZE;
}

void pmm_free_pages(uint64_t phys, size_t n) {
    uint64_t idx = phys / PAGE_SIZE;
    for (size_t k = 0; k < n; k++)
        if (idx + k < total_pages && test_bit(idx + k)) { clear_bit(idx + k); free_pages++; }
    if (idx < hint) hint = idx < 256 ? 256 : idx;
}
