#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "animations/qmk_underglow.h"

static uint16_t now = 65500;
uint16_t sync_timer_read(void) { return now; }
void ws2812_setleds(rgb_led_t *pixels, uint16_t count) { abort(); }

int main(void) {
    // Accumulate the first 8 seconds of every preset across timer wraps.
    // Zero = Off. Static colours must stay fixed, all other presets must move.
    for (uint8_t mode = 0; mode < MODULE_QMK_COUNT; ++mode) {
        module_rgblight_select(mode, (HSV){10, 255, 255}, 100);
        rgb_led_t first[MODULE_REAR_LEDS];
        memcpy(first, module_rgblight_frame(), sizeof(first));
        bool changed = false, lit = false;
        for (int t = 0; t < 8000; t += 5) {
            now += 5;
            module_rgblight_tick();
            const rgb_led_t *leds = module_rgblight_frame();
            if (memcmp(first, leds, sizeof(first))) changed = true;
            for (int i = 0; i < MODULE_REAR_LEDS; ++i) {
                if (leds[i].r || leds[i].g || leds[i].b) lit = true;
            }
        }
        assert(lit == (mode != 0));
        assert(changed == (mode >= 2 && (mode < 25 || mode > 34)));
        if (mode >= 25 && mode <= 34) {
            const uint8_t ranges[] = {255,170,127,85,64};
            int variant = mode - 25;
            for (unsigned i = 0; i < MODULE_REAR_LEDS; ++i) {
                int delta = i * ranges[variant / 2] / MODULE_REAR_LEDS;
                RGB expected = hsv_to_rgb((HSV){10 + (variant % 2 ? -delta : delta), 255, 255});
                assert(!memcmp(first+i, &expected, sizeof(expected)));
            }
        }
        // White and near-white are valid settings, including random Twinkle.
        for (uint8_t s = 0; s < 2; s++) {
            module_rgblight_color(0, s);
            for (int n = 0; n < 400; ++n) { now += 30; module_rgblight_tick(); }
        }
    }
    module_rgblight_select(0, (HSV){0,0,255}, 0);
    const rgb_led_t black[MODULE_REAR_LEDS] = {0};
    assert(!memcmp(black, module_rgblight_frame(), sizeof(black)));
    puts("QMK RGBLight PASS: Off, 42 modes, static/dynamic output, every gradient pixel, timer wrap, saturation 0/1, no direct flush.");
}
