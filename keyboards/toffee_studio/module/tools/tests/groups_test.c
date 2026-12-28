// Test production group rendering/map/autosave; QMK and rear renderer are explicit adapters.
#include <assert.h>
#include "../../lighting/groups.h"
#include "../../lighting/lighting.h"
#include "../../lighting/power.h"
#include "../../animations/manager.h"
#include "usb_device_state.h"
#include "rgb_matrix.h"
#include <lib/lib8tion/lib8tion.h>

rgb_led_t rgb_matrix_ws2812_array[201];
animation_config_t g_underglow_config;
static uint32_t now;
static uint8_t qmk_mode, qmk_flags, qmk_speed;
static HSV qmk_hsv;
static bool qmk_enabled, saved_available;
static unsigned saves;
static module_lighting_state_t saved;
static bool storage_fail, rear_fail;
static unsigned rescue_flushes;
static void rescue_flush(void) {
    for (unsigned i = 0; i < RGB_MATRIX_LED_COUNT; i++) {
        RGB c = rgb_matrix_ws2812_array[i]; assert(!c.r && !c.g && !c.b);
    }
    rescue_flushes++;
}
const rgb_matrix_driver_t rgb_matrix_driver = {.flush = rescue_flush};
bool underglow_rescue_off(void) {g_underglow_config.brightness = 0; return !rear_fail;}
enum usb_device_state usb_device_state = USB_DEVICE_STATE_CONFIGURED;
void notify_usb_device_state_change_user(enum usb_device_state state) {(void)state;}
uint32_t timer_read32(void) {return now;}
uint32_t timer_elapsed32(uint32_t last) {return now - last;}
void rgb_matrix_enable_noeeprom(void) {qmk_enabled = true;}
void rgb_matrix_set_flags_noeeprom(uint8_t flags) {qmk_flags = flags;}
void rgb_matrix_mode_noeeprom(uint8_t mode) {qmk_mode = mode;}
void rgb_matrix_set_speed_noeeprom(uint8_t speed) {qmk_speed = speed;}
void rgb_matrix_sethsv_noeeprom(uint8_t h, uint8_t s, uint8_t v) {qmk_hsv = (HSV){h, s, v};}
void rgb_matrix_set_color(uint16_t i, uint8_t r, uint8_t g, uint8_t b) {
    assert(i < 201); rgb_matrix_ws2812_array[i] = (RGB){.r = r, .g = g, .b = b};
}
void rgb_matrix_set_color_all(uint8_t r, uint8_t g, uint8_t b) {
    for (unsigned i = 0; i < 201; i++) rgb_matrix_set_color(i, r, g, b);
}
// Identity value curve for the host fixture. Hardware uses QMK's CIE table.
RGB hsv_to_rgb(HSV hsv) {
    return (RGB){.r=hsv.v, .g=hsv.s ? 0 : hsv.v, .b=hsv.s ? 0 : hsv.v};
}
RGB hsv_to_rgb_nocie(HSV hsv) {return (RGB){.r = hsv.v, .g = hsv.s, .b = hsv.h};}
void underglow_manager_init(void) {memset(&g_underglow_config, 0, sizeof(g_underglow_config));}
void underglow_manager_set_brightness(uint8_t value) {g_underglow_config.brightness = value;}
void underglow_manager_next_anim(void) {}
void underglow_manager_task(void) {
    for (unsigned i = 0; i < 201; i++)
        if (g_led_config.flags[i] == LED_FLAG_UNDERGLOW) rgb_matrix_set_color(i, 30, 40, 50);
}
void load_underglow_config(void) {}
static unsigned rear_saves;
void schedule_underglow_save(void) {rear_saves++;}
void underglow_persistence_task(void) {}
bool lighting_storage_load(module_lighting_state_t *s) {
    if (saved_available) *s = saved;
    return saved_available;
}
bool lighting_storage_save(const module_lighting_state_t *s) {
    if (storage_fail) return false;
    saved = *s; saves++; saved_available = true; return true;
}

static void qmk_render(void) {
    for (unsigned i = 0; i < 201; i++) {
        if (HAS_FLAGS(g_led_config.flags[i], LED_FLAG_KEYLIGHT)) rgb_matrix_set_color(i, 120, 80, 40);
        else rgb_matrix_set_color(i, 255, 255, 255); // Must be cleared/overwritten.
    }
    lighting_task();
    // This suite inspects the renderer and startup contract independently of
    // electrical profile selection. The actual final driver has its own suite.
    uint16_t startup = lighting_startup_scale();
    for (unsigned i = 0; i < RGB_MATRIX_LED_COUNT; i++) {
        RGB c = rgb_matrix_ws2812_array[i];
        rgb_matrix_ws2812_array[i] = (RGB){.r = c.r * startup / 1000, .g = c.g * startup / 1000, .b = c.b * startup / 1000};
    }
}
#include "parser_test.c"
#include "startup_test.c"
#include "boot_reset_test.c"
#include "badge_animation_test.c"
#ifdef MODULE_MANUAL_MEASUREMENT
#include "manual_test.c"
#elif defined(MODULE_EXTENSIVE_TEST)
#include "test_mode_test.c"
#endif
int main(void) {
    lighting_init();
    rgb_led_t rear_pixels[MODULE_REAR_LEDS];
    for (uint8_t i = 0; i < MODULE_REAR_LEDS; ++i) rear_pixels[i] = (RGB){.r=i+1,.b=255};
    uint8_t ids[] = {90,89,88,87,86,85,84,82,81,33,32,1,3,5,8,9,11,12,14,16,48,49};
    lighting_draw_rear(rear_pixels, 255);
    for (uint8_t i = 0; i < MODULE_REAR_LEDS; ++i) {
        assert(g_led_config.flags[ids[i]] == LED_FLAG_UNDERGLOW);
        assert(rgb_matrix_ws2812_array[ids[i]].r == i+1);
    }
    lighting_draw_rear(rear_pixels, 0);
    for (uint8_t i = 0; i < MODULE_REAR_LEDS; ++i) assert(!rgb_matrix_ws2812_array[ids[i]].b);
    test_boot_lighting_reset();
    test_startup_lighting();
#ifndef MODULE_EXTENSIVE_TEST
    test_badge_animations();
#endif
    // Start the pre-existing regression suites with a clean persistence fixture.
    saved_available = false;
    saves = 0;
    now = 0;
#ifdef MODULE_MANUAL_MEASUREMENT
    test_manual_firmware();
#elif defined(MODULE_EXTENSIVE_TEST)
    test_temporary_firmware();
#else
    lighting_init();
    qmk_render();
    now = MODULE_LIGHTING_STARTUP_DELAY_MS + MODULE_LIGHTING_STARTUP_FADE_MS;
    qmk_render();
#include "../../lighting/edition.h"
    assert(qmk_mode == RGB_MATRIX_SOLID_COLOR && module_lighting_state.badge_effect == 1);
    assert(qmk_hsv.h == MODULE_BLUE_HUE && qmk_hsv.s == MODULE_BLUE_SAT);
    assert(module_lighting_state.badge.hue == qmk_hsv.h && module_lighting_state.badge.saturation == qmk_hsv.s);
    assert(saves == 0);
    now = 0; // Existing debounce tests below use a zero-based clock.
    unsigned front = 0, badge = 0, rear = 0;
    for (unsigned i = 0; i < 201; i++) {
        if (HAS_FLAGS(g_led_config.flags[i], LED_FLAG_KEYLIGHT)) front++;
        if (g_led_config.flags[i] == LED_FLAG_INDICATOR) badge++;
        if (g_led_config.flags[i] == LED_FLAG_UNDERGLOW) rear++;
        assert(lighting_is_front_led(i) == (HAS_FLAGS(g_led_config.flags[i], LED_FLAG_KEYLIGHT)));
    }
    assert(front == 66 && badge == 16 && rear == 22);
    module_lighting_state_t before = module_lighting_state;
    animation_config_t saved_rear = g_underglow_config;
    module_lighting_state.front = (front_config_t){1, 0, 255, 255, 255};
    module_lighting_state.badge = (badge_config_t){1, 255, 255, 255}; // Fixture renders as white.
    module_lighting_state.badge_effect = 1;
    g_underglow_config.current_animation_id = MODULE_QMK_FIRST + 1;
    g_underglow_config.color.s = 0;
    uint8_t limits[3];
    lighting_invalidate_limit();
    lighting_output_limits(limits);
    assert(limits[0] == 30 && limits[1] == 36);
#ifdef MODULE_CURRENT_UNLIMITED
    assert(limits[2] == 255);
#else
    assert(limits[2] == (module_power_profile.revision == 18 ? 24 : 159));
    uint8_t full = limits[2];
    g_underglow_config.brightness = 255;
    lighting_groups_schedule_save();
    assert(g_underglow_config.brightness == full && rear_saves == 1);
    module_lighting_state.front.effect = 0;
    lighting_invalidate_limit();
    lighting_output_limits(limits);
    assert(limits[2] > full);
    lighting_groups_schedule_save();
    assert(g_underglow_config.brightness == full && rear_saves == 1);
    g_underglow_config.current_animation_id = MODULE_QMK_FIRST;
    lighting_invalidate_limit();
    lighting_output_limits(limits);
    assert(limits[2] == 255);
#endif
    module_lighting_state = before;
    g_underglow_config = saved_rear;
    lighting_invalidate_limit();
    assert(g_led_config.matrix_co[0][6] == 103); // Repaired top-row package.
    assert(g_led_config.matrix_co[0][7] == 83 && g_led_config.matrix_co[1][6] == 83);
    assert(g_led_config.matrix_co[7][0] == 18 && g_led_config.matrix_co[6][0] == 18);
    assert(qmk_enabled && qmk_flags == LED_FLAG_KEYLIGHT && qmk_hsv.v == 102);
    for (uint8_t effect = 0; effect < MODULE_FRONT_EFFECT_COUNT; effect++) {
        front_config_t f = {effect, 200, 37, 80, 190};
        badge_config_t b = {1, 25, 170, 255};
        assert(lighting_set_front(&f));
        assert(lighting_set_badge(&b));
        assert(qmk_enabled && qmk_mode && qmk_speed == 200);
        assert(qmk_hsv.v == (effect ? 37 : 0));
        assert(memcmp(&module_lighting_state.front, &f, 5) == 0);
        qmk_render();
        for (unsigned i = 0; i < 201; i++) {
            RGB c = rgb_matrix_ws2812_array[i];
            if (g_led_config.flags[i] == LED_FLAG_INDICATOR) assert(c.r == 25 && c.g == 255 && c.b == 170);
            if (g_led_config.flags[i] == LED_FLAG_UNDERGLOW) assert(c.r == 30 && c.g == 40 && c.b == 50);
            if (!g_led_config.flags[i]) assert(!c.r && !c.g && !c.b);
        }
    }
    for (unsigned i = 0; i < 104; i++) {
        if (!lighting_is_front_led(i)) continue;
        for (unsigned brightness = 0; brightness <= 255; brightness++) {
            keylight_set_brightness(i, brightness);
            qmk_render();
            assert(lighting_get_led_brightness(i) == brightness);
            RGB c = rgb_matrix_ws2812_array[i];
            assert(c.r == scale8(120, brightness) && c.g == scale8(80, brightness) && c.b == scale8(40, brightness));
            assert(rgb_matrix_ws2812_array[68].r == 25 && rgb_matrix_ws2812_array[90].r == 30);
        }
    }
    module_lighting_state_t previous = module_lighting_state;
    front_config_t invalid_front = {MODULE_FRONT_EFFECT_COUNT, 1, 2, 3, 4};
    badge_config_t invalid_badge = {2, 1, 2, 3};
    assert(!lighting_set_front(&invalid_front) && !lighting_set_badge(&invalid_badge));
    assert(memcmp(&previous, &module_lighting_state, sizeof(previous)) == 0);
    now = 999; lighting_groups_persistence_task(); assert(saves == 0);
    lighting_groups_schedule_save(); now = 1998; lighting_groups_persistence_task(); assert(saves == 0);
    now = 1999; lighting_groups_persistence_task(); assert(saves == 1);
    lighting_groups_persistence_task(); assert(saves == 1);
    lighting_groups_init(); assert(memcmp(&saved, &module_lighting_state, sizeof(saved)) == 0);
    now = UINT32_MAX - 500; lighting_groups_schedule_save();
    now = 498; lighting_groups_persistence_task(); assert(saves == 1);
    now = 499; lighting_groups_persistence_task(); assert(saves == 2);
    puts("Groups PASS: 104-package map, 45 front modes, independent badge/rear, 16,896 per-key levels, debounce/reboot/timer wrap.");
    test_parser();
#endif
    test_persistent_rescue();
}
