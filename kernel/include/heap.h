#pragma once
#include <stddef.h>
int    heap_init(size_t pages);
void  *kmalloc(size_t n);
void   kfree(void *p);
size_t heap_free_bytes(void);
