#include <stdint.h>
#include <stddef.h>
#include "pmm.h"
#include "heap.h"
#include "console.h"

#define HEAP_MAGIC 0xC45F1A00u
struct block {
    size_t size;                 /* payload bytes */
    struct block *next, *prev;   /* address-ordered list */
    uint32_t free, magic;
};                               /* 32 bytes, keeps payload 16-byte aligned */

static struct block *head;
static uintptr_t heap_begin, heap_limit;

int heap_init(size_t pages) {
    uint64_t p = pmm_alloc_pages(pages);
    if (!p) return -1;
    head = phys_to_virt(p);
    if (!head || pages == 0) return -1;
    heap_begin = (uintptr_t)head;
    heap_limit = heap_begin + pages * PAGE_SIZE;
    head->size = pages * PAGE_SIZE - sizeof(struct block);
    head->next = head->prev = NULL;
    head->free = 1; head->magic = HEAP_MAGIC;
    return 0;
}

void *kmalloc(size_t n) {
    if (!head || n > (size_t)-1 - 15) return NULL;
    n = (n + 15) & ~(size_t)15;
    if (!n) n = 16;
    for (struct block *b = head; b; b = b->next) {
        if (!b->free || b->size < n) continue;
        if (b->size >= n + sizeof(struct block) + 16) {      /* split */
            struct block *nb = (struct block *)((uint8_t *)(b + 1) + n);
            nb->size = b->size - n - sizeof(struct block);
            nb->free = 1; nb->magic = HEAP_MAGIC;
            nb->prev = b; nb->next = b->next;
            if (b->next) b->next->prev = nb;
            b->next = nb; b->size = n;
        }
        b->free = 0;
        return b + 1;
    }
    return NULL;
}

void kfree(void *p) {
    if (!p) return;
    uintptr_t addr = (uintptr_t)p;
    if (addr < heap_begin + sizeof(struct block) || addr >= heap_limit || (addr & 15u)) {
        kprintf("[CK] heap: rejected invalid free of %lx\n", (uint64_t)p);
        return;
    }
    struct block *b = (struct block *)p - 1;
    if ((uintptr_t)b < heap_begin || (uintptr_t)(b + 1) > heap_limit ||
        b->magic != HEAP_MAGIC || b->free) {
        kprintf("[CK] heap: rejected invalid free of %lx\n", (uint64_t)p);
        return;
    }
    b->free = 1;
    if (b->next && b->next->free) {                          /* merge with next */
        b->size += sizeof(struct block) + b->next->size;
        b->next = b->next->next;
        if (b->next) b->next->prev = b;
    }
    if (b->prev && b->prev->free) {                          /* merge with previous */
        b->prev->size += sizeof(struct block) + b->size;
        b->prev->next = b->next;
        if (b->next) b->next->prev = b->prev;
    }
}

size_t heap_free_bytes(void) {
    size_t t = 0;
    for (struct block *b = head; b; b = b->next) if (b->free) t += b->size;
    return t;
}
