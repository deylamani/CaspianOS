#include "io.h"
#include "pit.h"
static volatile uint64_t ticks;
void pit_init(uint32_t hz) {
    if (hz == 0) hz = 100;
    uint32_t div = 1193182 / hz;
    if (div == 0) div = 1;
    if (div > 65535) div = 65535;
    outb(0x43, 0x36);
    outb(0x40, div & 0xFF);
    outb(0x40, (div >> 8) & 0xFF);
}
void pit_tick(void) { ticks++; }
uint64_t pit_ticks(void) { return ticks; }
