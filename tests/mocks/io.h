#pragma once
#include <stdint.h>

uint8_t mock_inb(uint16_t port);
void mock_outb(uint16_t port, uint8_t value);
uint32_t mock_inl(uint16_t port);
void mock_outl(uint16_t port, uint32_t value);

static inline uint8_t inb(uint16_t port) { return mock_inb(port); }
static inline void outb(uint16_t port, uint8_t value) { mock_outb(port, value); }
static inline uint32_t inl(uint16_t port) { return mock_inl(port); }
static inline void outl(uint16_t port, uint32_t value) { mock_outl(port, value); }
