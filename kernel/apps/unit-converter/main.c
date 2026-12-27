#include <stdint.h>
#include "caspian_app.h"

#define INPUT_LIMIT 24
static const caspian_app_api_v1_t *convert_api;
static int32_t convert_window = -1;
static char input[INPUT_LIMIT];
static uint32_t input_length;
static uint32_t category;
static uint32_t reverse;
static char output[32] = "Enter a value, then press Enter.";
static int32_t conversion_status;

static int parse_value(int32_t *cents) {
    uint32_t i = 0, whole = 0, fraction = 0, fractional_digits = 0;
    int negative = 0, decimal = 0, have_digit = 0;
    if (input[0] == '-') {
        negative = 1;
        i++;
    }
    for (; i < input_length; i++) {
        if (input[i] == '.') {
            if (decimal) return 0;
            decimal = 1;
            continue;
        }
        if (input[i] < '0' || input[i] > '9') return 0;
        have_digit = 1;
        if (!decimal) {
            if (whole > 999999u / 10u ||
                (whole == 999999u / 10u && (uint32_t)(input[i] - '0') > 999999u % 10u))
                return 0;
            whole = whole * 10u + (uint32_t)(input[i] - '0');
        } else {
            if (fractional_digits == 2) return 0;
            fraction = fraction * 10u + (uint32_t)(input[i] - '0');
            fractional_digits++;
        }
    }
    if (!have_digit) return 0;
    if (fractional_digits == 1) fraction *= 10u;
    int32_t result = (int32_t)(whole * 100u + fraction);
    *cents = negative ? -result : result;
    return 1;
}

#define RATIO_ROUND(value, divisor) \
    ((value) >= 0 ? ((value) + (divisor) / 2) / (divisor) : \
     -((-(value) + (divisor) / 2) / (divisor)))

static void format_value(int32_t cents) {
    uint32_t pos = 0;
    if (cents < 0) {
        output[pos++] = '-';
        cents = -cents;
    }
    uint32_t whole = (uint32_t)cents / 100u;
    uint32_t fraction = (uint32_t)cents % 100u;
    char reverse_digits[10];
    uint32_t count = 0;
    do {
        reverse_digits[count++] = (char)('0' + whole % 10);
        whole /= 10;
    } while (whole && count < sizeof(reverse_digits));
    while (count) output[pos++] = reverse_digits[--count];
    output[pos++] = '.';
    output[pos++] = (char)('0' + fraction / 10);
    output[pos++] = (char)('0' + fraction % 10);
    output[pos] = 0;
    conversion_status = 0;
}

static void calculate(void) {
    if (!input_length) return;
    int32_t input_cents;
    if (!parse_value(&input_cents)) {
        conversion_status = 1;
        output[0] = 0;
        return;
    }
    int64_t value = input_cents, result;
    if (category == 0)
        result = reverse ? RATIO_ROUND(value * 100000, 328084)
                         : RATIO_ROUND(value * 328084, 100000);
    else if (category == 1)
        result = reverse ? RATIO_ROUND(value * 100000, 220462)
                         : RATIO_ROUND(value * 220462, 100000);
    else
        result = reverse ? RATIO_ROUND((value - 3200) * 5, 9)
                         : RATIO_ROUND(value * 9, 5) + 3200;
    if (result > 2147483647LL || result < -2147483647LL) {
        conversion_status = 1;
        output[0] = 0;
        return;
    }
    format_value((int32_t)result);
}

static void converter_draw(int32_t id, int32_t x, int32_t y,
                           int32_t width, int32_t height) {
    (void)id;
    (void)height;
    convert_api->fill_rect(x, y, width, height, 0xF5F7FB);
    convert_api->draw_text(x + 18, y + 16, "Unit Converter", 0x243247, 2);
    convert_api->draw_text(x + 18, y + 54, "Choose a category:", 0x40516A, 1);
    const char *labels[3] = {"Length", "Mass", "Temperature"};
    for (uint32_t i = 0; i < 3; i++) {
        int32_t bx = x + 18 + (int32_t)i * 112;
        convert_api->fill_rect(bx, y + 76, 102, 34, i == category ? 0x3DA5F4 : 0xD9E2EF);
        convert_api->draw_text(bx + 10, y + 88, labels[i],
                               i == category ? 0xFFFFFF : 0x243247, 1);
    }
    const char *units_a[3] = {"metres", "kilograms", "Celsius"};
    const char *units_b[3] = {"feet", "pounds", "Fahrenheit"};
    convert_api->fill_rect(x + 18, y + 126, 102, 34, reverse ? 0xD9E2EF : 0x3DA5F4);
    convert_api->fill_rect(x + 132, y + 126, 102, 34, reverse ? 0x3DA5F4 : 0xD9E2EF);
    convert_api->draw_text(x + 32, y + 138, reverse ? units_b[category] : units_a[category],
                           reverse ? 0x243247 : 0xFFFFFF, 1);
    convert_api->draw_text(x + 146, y + 138, reverse ? units_a[category] : units_b[category],
                           reverse ? 0xFFFFFF : 0x243247, 1);
    convert_api->draw_text(x + 18, y + 183, "Input:", 0x40516A, 1);
    convert_api->fill_rect(x + 18, y + 202, width - 36, 34, 0xFFFFFF);
    convert_api->draw_text(x + 28, y + 213, input_length ? input : "type a number...",
                           0x243247, 1);
    convert_api->draw_text(x + 18, y + 254, "Result:", 0x40516A, 1);
    convert_api->draw_text(x + 18, y + 276,
                           conversion_status ? "Invalid value or outside supported range." : output,
                           conversion_status ? 0xA33232 : 0x153E75, 2);
    convert_api->draw_text(x + 18, y + 326, "Enter up to 2 decimals; +/-; Enter converts; Backspace edits.",
                           0x40516A, 1);
}

static void converter_key(int32_t id, int32_t key) {
    (void)id;
    if (key == '\n') calculate();
    else if (key == '\b' && input_length) input[--input_length] = 0;
    else if ((key == '-' && input_length == 0) ||
             key == '.' || (key >= '0' && key <= '9')) {
        int has_dot = 0;
        for (uint32_t i = 0; i < input_length; i++) if (input[i] == '.') has_dot = 1;
        if (key == '.' && has_dot) return;
        if (input_length + 1 < INPUT_LIMIT) {
            input[input_length++] = (char)key;
            input[input_length] = 0;
        }
    } else if (key == 'c' || key == 'C') {
        input_length = 0;
        input[0] = 0;
        output[0] = 0;
    }
}

static void converter_click(int32_t id, int32_t x, int32_t y) {
    (void)id;
    if (y >= 76 && y < 110 && x >= 18 && x < 354) {
        uint32_t choice = (uint32_t)(x - 18) / 112;
        if (choice < 3) category = choice;
    } else if (y >= 126 && y < 160) {
        if (x >= 18 && x < 120) reverse = 0;
        else if (x >= 132 && x < 234) reverse = 1;
    } else if (y >= 202 && y < 236) calculate();
}

static int32_t converter_open(const caspian_app_api_v1_t *api) {
    if (!api || api->abi_version != CASPIAN_APP_ABI_V1 ||
        api->struct_size < sizeof(caspian_app_api_v1_t)) return -1;
    convert_api = api;
    if (convert_window >= 0 && api->window_is_open(convert_window)) {
        api->window_focus(convert_window);
        return convert_window;
    }
    input_length = 0;
    input[0] = 0;
    category = 0;
    reverse = 0;
    conversion_status = 0;
    convert_window = api->window_open("Unit Converter", 210, 110, 390, 410,
                                      converter_draw, converter_key, converter_click);
    return convert_window;
}

CASPIAN_APP_REGISTER(caspian_unit_converter) = {
    .abi_version = CASPIAN_APP_ABI_V1,
    .struct_size = sizeof(caspian_app_v1_t),
    .id = "unit-converter",
    .title = "Unit Converter",
    .open = converter_open
};
