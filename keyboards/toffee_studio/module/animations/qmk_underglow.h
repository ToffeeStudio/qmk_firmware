#pragma once

#include "color.h"

// Leave Module IDs 0–9 in place for existing EEPROM records and HID clients.
enum { MODULE_QMK_FIRST = 10, MODULE_QMK_COUNT = 43, MODULE_REAR_LEDS = 22 };

void module_rgblight_tick(void);
void module_rgblight_select(uint8_t mode, HSV color, uint8_t speed);
void module_rgblight_color(uint8_t hue, uint8_t saturation);
void module_rgblight_speed(uint8_t speed);
const rgb_led_t *module_rgblight_frame(void);
