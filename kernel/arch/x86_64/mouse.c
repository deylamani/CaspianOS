#include <stdint.h>
#include "io.h"
#include "interrupts.h"
#include "pic.h"
#include "mouse.h"
#include "serial.h"

static volatile int mx, my, mb;
static volatile int wheel_acc;
static volatile uint8_t pbuf[4];
static volatile int pkt_n, pkt_size;

/* Edge-triggered click queue: presses are latched in the IRQ handler so a
   click is never lost even if the desktop is busy repainting. */
#define CLICK_Q 16
struct mclick { int16_t x, y; uint8_t btn; };
static volatile struct mclick cq[CLICK_Q];
static volatile int cq_head, cq_tail;
static volatile int last_btns;

static void click_push(int x, int y, int btn) {
    int next = (cq_head + 1) % CLICK_Q;
    if (next == cq_tail) return;
    cq[cq_head].x = (int16_t)x; cq[cq_head].y = (int16_t)y; cq[cq_head].btn = (uint8_t)btn;
    cq_head = next;
}
int mouse_pop_click(int *x, int *y, int *btn) {
    if (cq_tail == cq_head) return 0;
    int i = cq_tail;
    if (x) *x = cq[i].x;
    if (y) *y = cq[i].y;
    if (btn) *btn = cq[i].btn;
    cq_tail = (i + 1) % CLICK_Q;
    return 1;
}

static int mwait_write(void) {
    for (int i = 0; i < 200000; i++) {
        if (!(inb(0x64) & 0x02)) return 0;
    }
    return -1;
}
static int mwait_read(void) {
    for (int i = 0; i < 200000; i++) {
        if (inb(0x64) & 0x01) return 0;
    }
    return -1;
}
static int mwrite(uint8_t v) {
    if (mwait_write()) return -1;
    outb(0x64, 0xD4);
    if (mwait_write()) return -1;
    outb(0x60, v);
    return 0;
}
static int mread(uint8_t *v) {
    if (mwait_read()) return -1;
    *v = inb(0x60);
    return 0;
}
static int mcmd(uint8_t v) {
    uint8_t ack;
    if (mwrite(v) || mread(&ack) || ack != 0xFA) return -1;
    return 0;
}
static void mflush(void) {
    for (int i = 0; i < 64; i++) {
        uint8_t st = inb(0x64);
        if (!(st & 0x01)) break;
        (void)inb(0x60);
    }
}
static int is_sync(uint8_t b) { return (b & 0x08) != 0; }
static void serial_hex8(uint8_t v) {
    static const char hex[] = "0123456789ABCDEF";
    char text[3] = { hex[v >> 4], hex[v & 0x0F], 0 };
    serial_puts(text);
}

static void on_mouse(void) {
    uint8_t b = inb(0x60);
    if (pkt_n == 0 && !is_sync(b)) return;
    pbuf[pkt_n++] = b;
    if (pkt_n < pkt_size) return;
    pkt_n = 0;
    if (pbuf[0] & 0xC0) return;   /* overflow: drop the whole packet */

    int dx = pbuf[1], dy = pbuf[2];
    if (pbuf[0] & 0x10) dx -= 256;
    if (pbuf[0] & 0x20) dy -= 256;
    /* Acceleration: slow moves stay precise, fast moves travel further.
       Lower these numbers if the pointer feels too fast. */
    int speed = (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy);
    int gain = speed > 10 ? 3 : speed > 3 ? 2 : 1;
    mx += dx * gain;
    my -= dy * gain;
    mb = pbuf[0] & 0x07;
    if (pkt_size == 4) {
        int wz = (int)(signed char)pbuf[3];
        if (wz) wheel_acc += wz;
    }
    int btns = mb & 3;
    int pressed = btns & ~last_btns;
    if (pressed & 1) { serial_puts("[MOUSE-TEST] left packet\n"); click_push(mx, my, 1); }
    if (pressed & 2) click_push(mx, my, 2);
    last_btns = btns;
}

void mouse_init(void) {
    int failure_stage = 1;
    pkt_n = 0; pkt_size = 3;
    mx = my = mb = wheel_acc = 0;
    cq_head = cq_tail = 0; last_btns = 0;
    /* disable auxiliary device while configuring */
    if (mwait_write()) goto failed;
    outb(0x64, 0xA7);
    mflush();
    if (mwait_write()) goto failed;
    outb(0x64, 0xA8);
    if (mwait_write()) goto failed;
    int keyboard_was_masked = pic_mask(1);
    outb(0x64, 0x20);
    failure_stage = 2;
    uint8_t st;
    if (mread(&st)) {
        if (keyboard_was_masked == 0) pic_unmask(1);
        goto failed;
    }
    if (keyboard_was_masked == 0) pic_unmask(1);
    st |= 2; st &= ~0x20;
    if (mwait_write()) goto failed;
    outb(0x64, 0x60);
    if (mwait_write()) goto failed;
    outb(0x60, st);

    failure_stage = 3;
    if (mcmd(0xF6)) goto failed;
    /* IntelliMouse magic: sample-rate sequence 200,100,80 then get device id */
    uint8_t id = 0;
    failure_stage = 4;
    int wheel_probe_failed = mcmd(0xF3) || mcmd(200) ||
        mcmd(0xF3) || mcmd(100) || mcmd(0xF3) || mcmd(80) ||
        mcmd(0xF2) || mread(&id);
    if (wheel_probe_failed) {
        failure_stage = 5;
        if (mcmd(0xF6)) goto failed;
    } else {
        pkt_size = (id == 3 || id == 4) ? 4 : 3;
    }

    /* 200 reports/s (the wheel probe leaves it at 80). Not fatal if refused. */
    (void)(mcmd(0xF3) || mcmd(200));

    failure_stage = 6;
    if (mcmd(0xE6) || mcmd(0xEA) || mcmd(0xF4)) goto failed;
    mflush();

    irq_register(12, on_mouse);
    pic_unmask(2);
    pic_unmask(12);
    serial_puts("[ OK ] PS/2 mouse on IRQ12\n");
    return;

failed:
    if (failure_stage == 1) serial_puts("[CK] PS/2 mouse unavailable: controller not ready\n");
    else if (failure_stage == 2) {
        serial_puts("[CK] PS/2 mouse unavailable: controller config read failed, status=0x");
        serial_hex8(inb(0x64));
        serial_puts("\n");
    }
    else if (failure_stage == 3) serial_puts("[CK] PS/2 mouse unavailable: defaults command failed\n");
    else if (failure_stage == 4) serial_puts("[CK] PS/2 mouse unavailable: wheel probe failed\n");
    else if (failure_stage == 5) serial_puts("[CK] PS/2 mouse unavailable: reset after probe failed\n");
    else serial_puts("[CK] PS/2 mouse unavailable: stream enable failed\n");
}

void mouse_poll(int *x, int *y, int *left, int *right) {
    *x = mx; *y = my; *left = mb & 1; *right = (mb >> 1) & 1;
}
void mouse_clamp(int w, int h) {
    if (mx < 0) mx = 0;
    if (mx > w - 1) mx = w - 1;
    if (my < 0) my = 0;
    if (my > h - 1) my = h - 1;
}
int mouse_wheel_get(void) { int w = wheel_acc; wheel_acc = 0; return w; }
