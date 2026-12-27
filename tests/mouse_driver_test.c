#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "interrupts.h"
#include "mouse.h"

#define QUEUE_SIZE 16

static uint8_t output[QUEUE_SIZE];
static unsigned output_head, output_tail;
static uint8_t command_byte = 0x01;
static int controller_present = 1;
static int controller_config_response = 1;
static int mouse_present = 1;
static int invalid_ack;
static int expect_aux;
static int expect_command_byte;
static uint8_t device_id;
static irq_handler_t mouse_irq;
static int registered_irq = -1;
static int unmask_count;
static int keyboard_masked;
static int keyboard_mask_count;
static int keyboard_restore_count;
static int diagnostic_count;

static void enqueue(uint8_t value) {
    unsigned next = (output_tail + 1) % QUEUE_SIZE;
    assert(next != output_head);
    output[output_tail] = value;
    output_tail = next;
}

uint8_t mock_inb(uint16_t port) {
    if (port == 0x64) {
        if (!controller_present) return 0xFF;
        return output_head != output_tail ? 0x01 : 0x00;
    }
    if (port == 0x60) {
        if (output_head == output_tail) return 0xFF;
        uint8_t value = output[output_head];
        output_head = (output_head + 1) % QUEUE_SIZE;
        return value;
    }
    return 0;
}

void mock_outb(uint16_t port, uint8_t value) {
    if (port == 0x64) {
        if (value == 0xD4) expect_aux = 1;
        else if (value == 0x20) {
            assert(keyboard_masked);
            if (controller_config_response) enqueue(command_byte);
        }
        else if (value == 0x60) expect_command_byte = 1;
        return;
    }
    if (port != 0x60) return;
    if (expect_command_byte) {
        command_byte = value;
        expect_command_byte = 0;
    } else if (expect_aux) {
        expect_aux = 0;
        if (!mouse_present) return;
        enqueue(invalid_ack ? 0x00 : 0xFA);
        if (value == 0xF2) enqueue(device_id);
    }
}

void irq_register(int irq, irq_handler_t fn) {
    registered_irq = irq;
    mouse_irq = fn;
}

void pic_unmask(int irq) {
    if (irq == 1) {
        keyboard_masked = 0;
        keyboard_restore_count++;
    }
    unmask_count++;
}

int pic_mask(int irq) {
    assert(irq == 1);
    int was_masked = keyboard_masked;
    keyboard_masked = 1;
    keyboard_mask_count++;
    return was_masked;
}

void serial_puts(const char *text) {
    (void)text;
    diagnostic_count++;
}

static void reset_test(int present, int bad_ack, uint8_t id) {
    output_head = output_tail = 0;
    command_byte = 0x01;
    controller_present = 1;
    controller_config_response = 1;
    mouse_present = present;
    invalid_ack = bad_ack;
    expect_aux = expect_command_byte = 0;
    device_id = id;
    mouse_irq = NULL;
    registered_irq = -1;
    unmask_count = diagnostic_count = 0;
    keyboard_masked = keyboard_mask_count = keyboard_restore_count = 0;
}

static void send_packet(const uint8_t *packet, unsigned count) {
    for (unsigned i = 0; i < count; i++) {
        enqueue(packet[i]);
        mouse_irq();
    }
}

static void test_wheel_mouse(void) {
    reset_test(1, 0, 3);
    mouse_init();
    assert(registered_irq == 12 && mouse_irq != NULL);
    assert(unmask_count == 3 && diagnostic_count == 1);
    const uint8_t packet[] = { 0x08, 0, 0, 2 };
    send_packet(packet, 4);
    assert(mouse_wheel_get() == 2);
    const uint8_t move_and_left[] = { 0x29, 5, 0xFB, 0 };
    send_packet(move_and_left, 4);
    int x, y, left, right, click_x, click_y, button;
    mouse_poll(&x, &y, &left, &right);
    assert(x == 5 && y == 5 && left == 1 && right == 0);
    assert(mouse_pop_click(&click_x, &click_y, &button));
    assert(click_x == 5 && click_y == 5 && button == 1);
    assert(!mouse_pop_click(&click_x, &click_y, &button));
    const uint8_t release_and_wheel[] = { 0x08, 0, 0, 0xFF };
    send_packet(release_and_wheel, 4);
    assert(mouse_wheel_get() == -1);
    const uint8_t move_and_right[] = { 0x1A, 0xFC, 3, 0 };
    send_packet(move_and_right, 4);
    mouse_poll(&x, &y, &left, &right);
    assert(x == 1 && y == 2 && left == 0 && right == 1);
    assert(mouse_pop_click(&click_x, &click_y, &button));
    assert(click_x == 1 && click_y == 2 && button == 2);
    mouse_clamp(1, 1);
    mouse_poll(&x, &y, &left, &right);
    assert(x == 0 && y == 0 && left == 0 && right == 1);
    assert(keyboard_mask_count == 1 && keyboard_restore_count == 1);
}

static void test_keyboard_mask_state_is_preserved(void) {
    reset_test(1, 0, 0);
    keyboard_masked = 1;
    mouse_init();
    assert(registered_irq == 12 && mouse_irq != NULL);
    assert(keyboard_mask_count == 1 && keyboard_restore_count == 0);
    assert(keyboard_masked && diagnostic_count == 1);
}

static void test_standard_mouse_fallback(void) {
    reset_test(1, 0, 0xFF);
    mouse_init();
    assert(registered_irq == 12 && mouse_irq != NULL);
    const uint8_t packet[] = { 0x08, 0, 0 };
    send_packet(packet, 3);
    const uint8_t trailing_wheel = 1;
    send_packet(&trailing_wheel, 1);
    assert(mouse_wheel_get() == 0);
    const uint8_t negative_and_left[] = { 0x39, 0xFF, 0xFE };
    send_packet(negative_and_left, 3);
    int x, y, left, right, click_x, click_y, button;
    mouse_poll(&x, &y, &left, &right);
    assert(x == -1 && y == 2 && left == 1 && right == 0);
    assert(mouse_pop_click(&click_x, &click_y, &button));
    assert(click_x == -1 && click_y == 2 && button == 1);
}

static void test_missing_or_unresponsive_mouse(void) {
    reset_test(0, 0, 0);
    mouse_init();
    assert(registered_irq == -1 && mouse_irq == NULL);
    assert(unmask_count == 1 && keyboard_restore_count == 1 && diagnostic_count == 1);

    reset_test(1, 1, 3);
    mouse_init();
    assert(registered_irq == -1 && mouse_irq == NULL);
    assert(unmask_count == 1 && keyboard_restore_count == 1 && diagnostic_count == 1);
}

static void test_missing_controller(void) {
    reset_test(0, 0, 0);
    controller_present = 0;
    mouse_init();
    assert(registered_irq == -1 && mouse_irq == NULL);
    assert(unmask_count == 0 && diagnostic_count == 1);
}

static void test_controller_read_timeout_restores_keyboard_irq(void) {
    reset_test(1, 0, 0);
    controller_config_response = 0;
    mouse_init();
    assert(registered_irq == -1 && mouse_irq == NULL);
    assert(keyboard_mask_count == 1 && keyboard_restore_count == 1);
    assert(!keyboard_masked && diagnostic_count >= 1);
}

int main(void) {
    test_wheel_mouse();
    test_keyboard_mask_state_is_preserved();
    test_standard_mouse_fallback();
    test_missing_or_unresponsive_mouse();
    test_missing_controller();
    test_controller_read_timeout_restores_keyboard_irq();
    puts("PS/2 mouse driver tests passed.");
    return 0;
}
