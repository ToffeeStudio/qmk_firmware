// Compile this checkout's RGBLight engine in isolation. Globally enabling
// RGBLIGHT would give it ownership of the same driver and EEPROM as RGB Matrix.
// QMK renders into led[] only. The Module composites that buffer before the
// normal startup, rescue and power-limited flush.
#include "qmk_underglow.h"
#define RGBLED_NUM MODULE_REAR_LEDS
#define RGBLIGHT_CUSTOM
#define RGBLIGHT_EFFECT_BREATHING
#define RGBLIGHT_EFFECT_RAINBOW_MOOD
#define RGBLIGHT_EFFECT_RAINBOW_SWIRL
#define RGBLIGHT_EFFECT_SNAKE
#define RGBLIGHT_EFFECT_KNIGHT
#define RGBLIGHT_EFFECT_CHRISTMAS
#define RGBLIGHT_EFFECT_STATIC_GRADIENT
#define RGBLIGHT_EFFECT_RGB_TEST
#define RGBLIGHT_EFFECT_ALTERNATING
#define RGBLIGHT_EFFECT_TWINKLE
#undef EEPROM_ENABLE
#include "rgblight.c"

_Static_assert(RGBLIGHT_MODES + 1 == MODULE_QMK_COUNT, "Check VIA RGBLight mode IDs including Off");

void rgblight_set(void) {
    // A frame is consumed by the matrix indicators callback, never sent here.
}

void module_rgblight_color(uint8_t hue, uint8_t saturation) {
    // QMK random Twinkle takes rand() modulo half the saturation.
    if (rgblight_config.mode >= RGBLIGHT_MODE_TWINKLE + 3 && saturation < 2) saturation = 2;
    rgblight_sethsv_noeeprom(hue, saturation, 255);
}

void module_rgblight_speed(uint8_t speed) {
    rgblight_set_speed_noeeprom(speed);
}

void module_rgblight_select(uint8_t mode, HSV color, uint8_t speed) {
    memset(led, 0, sizeof(led));
    rgblight_config.enable = mode != 0;
    if (!mode) {
        rgblight_timer_disable();
        return;
    }
    rgblight_mode_noeeprom(mode);
    module_rgblight_color(color.h, color.s);
    module_rgblight_speed(speed);
    module_rgblight_tick();
}

// Run on the scan clock, not the 16 ms matrix flush clock. QMK's fastest
// breathing and twinkle variants advance every 5 ms.
void module_rgblight_tick(void) {
    rgblight_timer_task();
}

const rgb_led_t *module_rgblight_frame(void) {
    return led;
}
