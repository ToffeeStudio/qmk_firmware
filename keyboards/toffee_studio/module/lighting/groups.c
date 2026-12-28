#include "groups.h"
#ifndef MODULE_EXTENSIVE_TEST
#    include "edition.h"
#endif
#include "power.h"
#include "animations/manager.h"
#include "lighting.h"
#include "persistence.h"
#include <string.h>
#include <lib/lib8tion/lib8tion.h>

module_lighting_state_t module_lighting_state;
static bool save_pending;
static uint32_t last_change;
static uint32_t badge_epoch, badge_last_press;
static bool badge_pulse_active;
static const uint8_t front_effects[MODULE_FRONT_EFFECT_COUNT] = {
    RGB_MATRIX_SOLID_COLOR,
    RGB_MATRIX_SOLID_COLOR,
    RGB_MATRIX_BREATHING,
    RGB_MATRIX_CYCLE_ALL,
    RGB_MATRIX_CYCLE_LEFT_RIGHT,
    RGB_MATRIX_CYCLE_UP_DOWN,
    RGB_MATRIX_GRADIENT_LEFT_RIGHT,
    RGB_MATRIX_GRADIENT_UP_DOWN,
    RGB_MATRIX_RAINBOW_BEACON,
    RGB_MATRIX_ALPHAS_MODS,
    RGB_MATRIX_BAND_SAT,
    RGB_MATRIX_BAND_VAL,
    RGB_MATRIX_BAND_PINWHEEL_SAT,
    RGB_MATRIX_BAND_PINWHEEL_VAL,
    RGB_MATRIX_BAND_SPIRAL_SAT,
    RGB_MATRIX_BAND_SPIRAL_VAL,
    RGB_MATRIX_RAINBOW_MOVING_CHEVRON,
    RGB_MATRIX_CYCLE_OUT_IN,
    RGB_MATRIX_CYCLE_OUT_IN_DUAL,
    RGB_MATRIX_CYCLE_PINWHEEL,
    RGB_MATRIX_CYCLE_SPIRAL,
    RGB_MATRIX_DUAL_BEACON,
    RGB_MATRIX_RAINBOW_PINWHEELS,
    RGB_MATRIX_RAINDROPS,
    RGB_MATRIX_JELLYBEAN_RAINDROPS,
    RGB_MATRIX_HUE_BREATHING,
    RGB_MATRIX_HUE_PENDULUM,
    RGB_MATRIX_HUE_WAVE,
    RGB_MATRIX_PIXEL_RAIN,
    RGB_MATRIX_PIXEL_FLOW,
    RGB_MATRIX_PIXEL_FRACTAL,
    RGB_MATRIX_TYPING_HEATMAP,
    RGB_MATRIX_DIGITAL_RAIN,
    RGB_MATRIX_SOLID_REACTIVE_SIMPLE,
    RGB_MATRIX_SOLID_REACTIVE,
    RGB_MATRIX_SOLID_REACTIVE_WIDE,
    RGB_MATRIX_SOLID_REACTIVE_MULTIWIDE,
    RGB_MATRIX_SOLID_REACTIVE_CROSS,
    RGB_MATRIX_SOLID_REACTIVE_MULTICROSS,
    RGB_MATRIX_SOLID_REACTIVE_NEXUS,
    RGB_MATRIX_SOLID_REACTIVE_MULTINEXUS,
    RGB_MATRIX_SPLASH,
    RGB_MATRIX_MULTISPLASH,
    RGB_MATRIX_SOLID_SPLASH,
    RGB_MATRIX_SOLID_MULTISPLASH,
};

#ifndef MODULE_EXTENSIVE_TEST
// Match the badge's linear control. CIE before the 30-step output range
// would make low saved settings (including the factory default) disappear.
RGB rgb_matrix_hsv_to_rgb(HSV hsv) {
    return hsv_to_rgb_nocie(hsv);
}
#endif

#if !defined(MODULE_EXTENSIVE_TEST) && !defined(MODULE_CURRENT_UNLIMITED)
// Reserve the brightest phase rather than chasing a moving animation frame.
// All loads use the same uA * 255 units as the final driver.
static uint64_t peak_load(uint8_t group, RGB colour, uint8_t maximum, bool moving_hue) {
    const uint16_t *coefficients = module_power_profile.channel_ua[group];
    colour.r = (uint16_t)colour.r * maximum / 255;
    colour.g = (uint16_t)colour.g * maximum / 255;
    colour.b = (uint16_t)colour.b * maximum / 255;
    if (!moving_hue) return module_power_weighted(colour, coefficients);
    // HSV can light two channels at peak. The least expensive channel
    // contributes the saturation floor for a conservative hue-independent bound.
    uint8_t hi = MAX(colour.r, MAX(colour.g, colour.b));
    uint8_t lo = MIN(colour.r, MIN(colour.g, colour.b));
    uint16_t least = MIN(coefficients[0], MIN(coefficients[1], coefficients[2]));
    return (uint64_t)hi * (coefficients[0] + coefficients[1] + coefficients[2]) - (hi - lo) * least;
}

static uint64_t rear_peak(uint8_t brightness) {
    uint8_t effect = g_underglow_config.current_animation_id;
    HSV hsv = g_underglow_config.color;
    if (effect < MODULE_QMK_FIRST) {
        hsv.v = brightness;
        if (effect >= 4) hsv.s = 0; // Legacy effects may change saturation.
        return MODULE_REAR_LEDS * peak_load(1, hsv_to_rgb(hsv), 255, effect >= 2);
    }
    uint8_t mode = effect - MODULE_QMK_FIRST;
    if (!mode) return 0;
    uint8_t level = hsv_to_rgb((HSV){0, 0, brightness}).r;
    // RGBLight uses full intensity colours before the Module's CIE dimmer.
    hsv.v = 255;
    if (mode == 35) return (uint64_t)MODULE_REAR_LEDS * level * module_power_profile.channel_ua[1][2]; // RGB Test, one channel.
    bool moving = (mode >= 6 && mode <= 14) || (mode >= 24 && mode <= 34) || mode >= 40;
    if (mode >= 40) hsv.s = 0; // Random twinkle varies saturation too.
    RGB c = hsv_to_rgb(hsv);
    c.r = scale8(c.r, level);
    c.g = scale8(c.g, level);
    c.b = scale8(c.b, level);
    unsigned count = MODULE_REAR_LEDS;
    if (mode >= 15 && mode <= 20) count = 4; // QMK snake length
    if (mode >= 21 && mode <= 23) count = 3; // QMK knight length
    if (mode == 36) count /= 2;
    return count * peak_load(1, c, 255, moving);
}

static uint8_t rear_maximum(void) {
    const module_power_profile_t *p = &module_power_profile;
    const front_config_t *front = &module_lighting_state.front;
    const badge_config_t *badge = &module_lighting_state.badge;
    uint64_t fixed = 0;
    if (front->effect) {
        HSV hsv = {front->hue, front->saturation, front->brightness};
        if (front->effect >= 10) hsv.s = 0;
        RGB c = rgb_matrix_hsv_to_rgb(hsv);
        for (unsigned i = 0; i < MODULE_MAPPED_LED_COUNT; ++i) {
            if (!lighting_is_front_led(i)) continue;
            uint8_t trim = module_lighting_state.overrides[i];
            RGB pixel = {.r = scale8(c.r, trim), .g = scale8(c.g, trim), .b = scale8(c.b, trim)};
            fixed += peak_load(0, pixel, p->front_max, front->effect > 2);
        }
    }
    if (badge->enabled && module_lighting_state.badge_effect) {
        bool rainbow = module_lighting_state.badge_effect == 3;
        RGB c = hsv_to_rgb_nocie((HSV){badge->hue, rainbow ? 255 : badge->saturation, badge->brightness});
        unsigned count = module_lighting_state.badge_effect == 4 ? 2 : 16;
        fixed += count * peak_load(2, c, p->badge_max, rainbow);
    }
    uint64_t budget = (uint64_t)module_power_led_budget(p) * 255000;
    uint16_t low = 0, high = 255;
    while (low < high) {
        uint8_t mid = (low + high + 1) / 2;
        if (fixed + rear_peak(mid) <= budget) low = mid;
        else high = mid - 1;
    }
    return low;
}
#endif

static uint8_t rear_limit;

void lighting_invalidate_limit(void) {
    rear_limit = 0;
}

uint8_t lighting_rear_limit(void) {
#if defined(MODULE_CURRENT_UNLIMITED) || defined(MODULE_EXTENSIVE_TEST)
    return 255;
#else
    if (!rear_limit) rear_limit = rear_maximum();
    return rear_limit;
#endif
}

// Latch the stable effect ceiling, never an individual dim animation frame.
// A later increase in headroom must not raise the user's setting.
static bool rear_clamped;

void lighting_clamp_rear(void) {
    uint8_t limit = lighting_rear_limit();
    if (g_underglow_config.brightness > limit) {
        g_underglow_config.brightness = limit;
        rear_clamped = true;
    }
}

void lighting_output_limits(uint8_t *out) {
    out[0] = module_power_profile.front_max;
    out[1] = module_power_profile.badge_max;
    out[2] = lighting_rear_limit();
}

static void apply_front(void) {
    front_config_t *front = &module_lighting_state.front;
    // Keep QMK rendering/flush active even when front is off, for independent rear/badge.
    rgb_matrix_enable_noeeprom();
    rgb_matrix_set_flags_noeeprom(LED_FLAG_KEYLIGHT);
    rgb_matrix_mode_noeeprom(front_effects[front->effect]);
    rgb_matrix_set_speed_noeeprom(front->speed);
    uint8_t value = front->effect ? scale8(front->brightness, RGB_MATRIX_MAXIMUM_BRIGHTNESS) : 0;
    rgb_matrix_sethsv_noeeprom(front->hue, front->saturation, value);
}

void lighting_groups_init(void) {
    lighting_invalidate_limit();
    memset(&module_lighting_state, 0, sizeof(module_lighting_state));
    memset(module_lighting_state.overrides, 255, sizeof(module_lighting_state.overrides));
#ifndef MODULE_EXTENSIVE_TEST
    // Both zones start near a peak channel of 12 after their independent caps.
    module_lighting_state.front = (front_config_t){1, 100, 102, MODULE_BLUE_HUE, MODULE_BLUE_SAT};
    module_lighting_state.badge = (badge_config_t){1, 85, MODULE_BLUE_HUE, MODULE_BLUE_SAT};
    module_lighting_state.badge_effect = 1;
#else
    module_lighting_state.front = (front_config_t){1, 100, 18, 0, 0};
    module_lighting_state.badge = (badge_config_t){1, 18, 0, 0};
    module_lighting_state.badge_effect = 1;
#endif
    module_lighting_state.badge_speed = 100;
    bool loaded = lighting_storage_load(&module_lighting_state);
    lighting_clamp_rear();
    save_pending = false;
    badge_epoch = timer_read32();
    badge_pulse_active = false;
    apply_front();
    uprintf("Lighting groups: %s saved front/badge/per-key state\n", loaded ? "restored" : "no");
}

void lighting_groups_schedule_save(void) {
    lighting_invalidate_limit();
    lighting_clamp_rear();
    // Never rewrite saved preferences just for booting a lower-budget image.
    if (rear_clamped) {
        schedule_underglow_save();
        rear_clamped = false;
    }
    save_pending = true;
    last_change = timer_read32();
}
void lighting_groups_persistence_task(void) {
#ifdef MODULE_EXTENSIVE_TEST
    return; // Temporary patterns must not overwrite the user's saved settings.
#endif
    if (!save_pending || timer_elapsed32(last_change) < 1000) return;
    if (!lighting_storage_save(&module_lighting_state)) {
        save_pending = false;
        uprintf("Lighting groups: ERROR saving state; stopped automatic retries\n");
        return;
    }
    save_pending = false;
    uprintf("Lighting groups: saved\n");
}
bool lighting_set_front(const front_config_t *config) {
    if (config->effect >= MODULE_FRONT_EFFECT_COUNT) return false;
    module_lighting_state.front = *config;
    apply_front();
    lighting_enable_underglow();
    lighting_groups_schedule_save();
    return true;
}
// Explicit recovery only: unlike ordinary test setters, this may persist zeros.
// Prefer stored preferences to temporary test colours/effects in RAM.
bool lighting_groups_rescue_off(void) {
    module_lighting_state_t target = module_lighting_state;
    lighting_storage_load(&target);
    target.front.brightness = 0;
    target.badge.brightness = 0;
    module_lighting_state = target;
    apply_front();
    save_pending = false;
    if (!lighting_storage_save(&target)) return false;
    module_lighting_state_t stored;
    return lighting_storage_load(&stored) && memcmp(&target, &stored, sizeof(target)) == 0;
}
bool lighting_set_badge(const badge_config_t *config) {
    // Existing solid-only protocol remains explicit and unchanged.
    return lighting_set_badge_animation(config, 1, 100);
}
bool lighting_set_badge_animation(const badge_config_t *config, uint8_t effect, uint8_t speed) {
    if (config->enabled > 1 || effect >= MODULE_BADGE_EFFECT_COUNT) return false;
    module_lighting_state.badge = *config;
    module_lighting_state.badge_effect = effect;
    module_lighting_state.badge_speed = speed;
    badge_epoch = timer_read32();
    badge_pulse_active = false;
    lighting_enable_underglow();
    lighting_groups_schedule_save();
    return true;
}
bool lighting_is_front_led(uint8_t index) {
    return index < MODULE_MAPPED_LED_COUNT && HAS_FLAGS(g_led_config.flags[index], LED_FLAG_KEYLIGHT);
}
uint8_t lighting_get_led_brightness(uint8_t index) {
    return module_lighting_state.overrides[index];
}
void lighting_groups_task(void) {
    for (uint16_t i = 0; i < RGB_MATRIX_LED_COUNT; i++) {
        if (!HAS_FLAGS(g_led_config.flags[i], LED_FLAG_KEYLIGHT)) rgb_matrix_set_color(i, 0, 0, 0);
    }
    const badge_config_t *badge = &module_lighting_state.badge;
    uint8_t effect = module_lighting_state.badge_effect;
    uint16_t period = 4000 - (uint16_t)module_lighting_state.badge_speed * 3500 / 255;
    // One lap spans 16 LEDs with 8 fractional bits between neighbours.
    uint16_t chase = (timer_elapsed32(badge_epoch) % period) * 4096u / period;
    uint8_t phase = chase >> 4;
    uint8_t position = 0;
    for (uint16_t i = 0; i < RGB_MATRIX_LED_COUNT; i++) {
        if (g_led_config.flags[i] != LED_FLAG_INDICATOR) continue;
        HSV hsv = {badge->hue, badge->saturation, badge->enabled && effect ? badge->brightness : 0};
        if (effect == 2) { // Breathing, independent of QMK front timing.
            uint8_t wave = phase < 128 ? phase * 2 : (255 - phase) * 2;
            hsv.v = (uint16_t)hsv.v * wave / 254;
        } else if (effect == 3) { // Rainbow cycle.
            hsv.h += phase;
            hsv.s = 255;
        } else if (effect == 4) { // Chase in the badge's electrical address order.
            // Crossfade the head and its fading tail, including the last-to-first step.
            static const uint16_t trail[16] = {256, 128, 40, 8};
            uint8_t age = ((chase >> 8) + 16 - position) & 15;
            uint8_t fraction = chase & 255;
            uint32_t level = trail[age] * (256 - fraction) + trail[(age + 1) & 15] * fraction;
            hsv.v = (hsv.v * level + 32768u) >> 16;
        } else if (effect == 5) { // Typing pulse; releases do not retrigger it.
            uint16_t duration = 1200 - (uint16_t)module_lighting_state.badge_speed * 1000 / 255;
            uint32_t age = timer_elapsed32(badge_last_press);
            if (badge_pulse_active && age < duration) hsv.v = (uint32_t)hsv.v * (duration - age) / duration;
            else { hsv.v = 0; badge_pulse_active = false; }
        }
        RGB color = hsv_to_rgb_nocie(hsv);
        rgb_matrix_set_color(i, color.r, color.g, color.b);
        position++;
    }
}
void lighting_badge_keypress(void) {
    badge_last_press = timer_read32();
    badge_pulse_active = true;
}
