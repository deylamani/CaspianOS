#include <stdint.h>
#include "selftest.h"
#include "console.h"
#include "pmm.h"
#include "heap.h"
#include "kstring.h"

void memory_selftest(void) {
    uint64_t before = pmm_free_count();
    uint64_t pg = pmm_alloc_pages(3);
    int ok = pg != 0;
    if (ok) { memset(phys_to_virt(pg), 0x5A, 3 * PAGE_SIZE); pmm_free_pages(pg, 3); }
    ok = ok && pmm_free_count() == before;
    console_tag(ok); kprintf("PMM self-test (alloc/write/free 3 pages)\n");

    size_t hb = heap_free_bytes();
    uint8_t *a = kmalloc(100), *b = kmalloc(5000), *c = kmalloc(64);
    ok = a && b && c;
    if (ok) {
        memset(a, 0xAB, 100); memset(b, 0xCD, 5000); memset(c, 0xEF, 64);
        ok = a[99] == 0xAB && b[4999] == 0xCD && c[63] == 0xEF && ((uint64_t)a % 16 == 0);
        kfree(b); kfree(a); kfree(c);
    }
    ok = ok && heap_free_bytes() == hb;
    console_tag(ok); kprintf("heap self-test (3 allocs, out-of-order frees, coalescing)\n");
}
