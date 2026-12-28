#include "manager.h"
#ifndef MODULE_EXTENSIVE_TEST
#    include "lighting/edition.h"
#endif
#include "quantum.h"
#include <lib/lib8tion/lib8tion.h>   // for scale8(), sin8(), etc.
#include "color.h"
#include "lighting/lighting.h"
#include "lighting/groups.h"
#include "persistence.h"

// --- Include all your animation modules here ---
// As you create new animations, you must include their header files.
#include "anim_breathing.h"
#include "anim_cycle_left_right.h"
#include "anim_cycle_up_down.h"
#include "anim_band_sat_left_right.h"
#include "anim_band_sat_up_down.h"
#include "anim_hue_breathing.h"
#include "anim_solid.h"
#include "anim_rainbow_vortex.h"
#include "anim_vortex.h"
#include "anim_comet_tail.h"



// The global configuration for the entire underglow system.
animation_config_t g_underglow_config;


// --- Master List of Animations ---
// Add a pointer to each new animation's public struct here.
// The order in this array determines the cycle order.
animation_t* underglow_animations[] = {
    &anim_solid,
    &anim_breathing,
    &anim_cycle_left_right,
    &anim_cycle_up_down,
    &anim_band_sat_left_right,
    &anim_band_sat_up_down,
    &anim_hue_breathing,
    &anim_rainbow_vortex,
    &anim_vortex,
    &anim_comet_tail,
};

_Static_assert(ARRAY_SIZE(underglow_animations) == MODULE_QMK_FIRST, "Preserve saved Module IDs");
const uint8_t UNDERGLOW_ANIMATION_COUNT = MODULE_QMK_FIRST + MODULE_QMK_COUNT;


/**
 * @brief Initializes the underglow animation manager.
 */
void underglow_manager_init(void) {
    const uint8_t initial_animation = ANIM_ID_SOLID;
    g_underglow_config.speed = 100;
#ifdef MODULE_EXTENSIVE_TEST
    g_underglow_config.brightness = MODULE_LED_DISCOVERY_BRIGHTNESS;
    g_underglow_config.color = (HSV){170, 255, 255};
#else
    g_underglow_config.brightness = 66;
    g_underglow_config.color = (HSV){MODULE_BLUE_HUE, MODULE_BLUE_SAT, 255};
#endif
    g_underglow_config.current_animation_id = initial_animation;
    g_underglow_config.active_animation = underglow_animations[initial_animation];

    // If the selected animation has an initialization function, run it.
    if (g_underglow_config.active_animation->init) {
        g_underglow_config.active_animation->init(g_underglow_config.active_animation->state);
    }
}

/**
 * @brief The main update task for the underglow system.
 */
void underglow_manager_task(void) {
    // Constrain the rendered level without writing to saved settings on boot.
    uint8_t brightness = MIN(g_underglow_config.brightness, lighting_rear_limit());
    if (g_underglow_config.current_animation_id >= MODULE_QMK_FIRST) {
        // Apply the same CIE brightness ceiling to every mode, including
        // RGB Test, Christmas and Breathing which generate their own values.
        uint8_t level = hsv_to_rgb((HSV){0, 0, brightness}).r;
        lighting_draw_rear(module_rgblight_frame(), level);
        return;
    }
    // Prepare the parameter struct that will be passed to the animation functions.
    animation_params_t params;
    params.time   = timer_read32();
    params.config = &g_underglow_config;
    params.state  = g_underglow_config.active_animation->state;

    for (uint16_t i = 0; i < RGB_MATRIX_LED_COUNT; i++) {
        // Check the flag of each LED. If it's not underglow, we skip it.
        if (HAS_FLAGS(g_led_config.flags[i], LED_FLAG_UNDERGLOW)) {
            params.led_index = i;
            params.pos       = g_led_config.point[i];

            // 1. Get the calculated color from the current animation's task function.
            HSV hsv_out = g_underglow_config.active_animation->task(&params);

            // 2. Apply the global brightness setting from our config.
            hsv_out.v = scale8(hsv_out.v, brightness);

            // 3. Convert the final HSV color to RGB.
            RGB rgb_out = hsv_to_rgb(hsv_out);

            // 4. Set the LED color, overwriting the default QMK effect for this LED.
            rgb_matrix_set_color(i, rgb_out.r, rgb_out.g, rgb_out.b);
        }
    }
}

/**
 * @brief Cycles to the next available underglow animation.
 */
void underglow_manager_next_anim(void) {
    uint8_t current = g_underglow_config.current_animation_id;
    uint8_t next = current < MODULE_QMK_FIRST || current + 1 == UNDERGLOW_ANIMATION_COUNT ? MODULE_QMK_FIRST : current + 1;
    underglow_manager_set_anim(next);
}

void underglow_manager_set_anim(uint8_t anim_id) {
    if (anim_id >= UNDERGLOW_ANIMATION_COUNT) return;
    g_underglow_config.current_animation_id = anim_id;
    if (anim_id >= MODULE_QMK_FIRST) {
        g_underglow_config.active_animation = NULL;
        module_rgblight_select(anim_id - MODULE_QMK_FIRST, g_underglow_config.color, g_underglow_config.speed);
    } else {
        animation_t *animation = underglow_animations[anim_id];
        g_underglow_config.active_animation = animation;
        if (animation->init) animation->init(animation->state);
    }
    lighting_invalidate_limit();
    lighting_clamp_rear();
    schedule_underglow_save();
}

/**
 * @brief Sets the global animation speed.
 * @param speed The new speed value (0-255).
 */
void underglow_manager_set_speed(uint8_t speed) {
    g_underglow_config.speed = speed;
    if (g_underglow_config.current_animation_id >= MODULE_QMK_FIRST) module_rgblight_speed(speed);
    schedule_underglow_save();
}

/**
 * @brief Sets the global animation color from HSV values.
 * @param h Hue (0-255)
 * @param s Saturation (0-255)
 * @param v Value/Brightness (0-255)
 */
void underglow_manager_set_color_hsv(uint8_t h, uint8_t s, uint8_t v) {
    underglow_manager_set_color_hs(h, s);
    underglow_manager_set_brightness(v);
}

/**
 * @brief Sets the global animation brightness (master dimmer).
 * @param brightness The new brightness value (0-255).
 */
void underglow_manager_set_brightness(uint8_t brightness) {
    g_underglow_config.brightness = MIN(brightness, lighting_rear_limit());
    schedule_underglow_save();
}

/**
 * @brief Sets the global animation color from HS values.
 *        The V (value) component is always set to 255 (max) to represent
 *        a pure color that can then be dimmed by the master brightness.
 * @param h Hue (0-255)
 * @param s Saturation (0-255)
 */
void underglow_manager_set_color_hs(uint8_t h, uint8_t s) {
    if (g_underglow_config.current_animation_id >= MODULE_QMK_FIRST) module_rgblight_color(h, s);
    lighting_invalidate_limit();
    g_underglow_config.color.h = h;
    g_underglow_config.color.s = s;
    g_underglow_config.color.v = 255; // Always use full value for the base color
    lighting_clamp_rear();
    schedule_underglow_save();
}

void underglow_manager_save(void) {
    save_underglow_config();
}
