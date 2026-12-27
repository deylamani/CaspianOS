#pragma once
#include <stdint.h>
static inline void outb(uint16_t p, uint8_t v)  { __asm__ volatile("outb %0, %1" : : "a"(v), "Nd"(p)); }
static inline uint8_t inb(uint16_t p)           { uint8_t v; __asm__ volatile("inb %1, %0" : "=a"(v) : "Nd"(p)); return v; }
static inline void outw(uint16_t p, uint16_t v) { __asm__ volatile("outw %0, %1" : : "a"(v), "Nd"(p)); }
static inline uint16_t inw(uint16_t p)          { uint16_t v; __asm__ volatile("inw %1, %0" : "=a"(v) : "Nd"(p)); return v; }
static inline void outl(uint16_t p, uint32_t v) { __asm__ volatile("outl %0, %1" : : "a"(v), "Nd"(p)); }
static inline uint32_t inl(uint16_t p)          { uint32_t v; __asm__ volatile("inl %1, %0" : "=a"(v) : "Nd"(p)); return v; }
static inline void insw(uint16_t p, void *a, uint32_t n)        { __asm__ volatile("rep insw"  : "+D"(a), "+c"(n) : "d"(p) : "memory"); }
static inline void outsw(uint16_t p, const void *a, uint32_t n) { __asm__ volatile("rep outsw" : "+S"(a), "+c"(n) : "d"(p) : "memory"); }
