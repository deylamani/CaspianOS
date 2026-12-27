#pragma once
#include <stdint.h>
#include <stddef.h>
struct limine_memmap_response;
#define PAGE_SIZE 4096ULL
int      pmm_init(struct limine_memmap_response *map, uint64_t hhdm_offset);
uint64_t pmm_alloc_pages(size_t n);              /* physical address of n contiguous pages, 0 on failure */
void     pmm_free_pages(uint64_t phys, size_t n);
uint64_t pmm_free_count(void);
uint64_t pmm_usable_count(void);
void    *phys_to_virt(uint64_t phys);            /* via Limine's higher-half direct map */
