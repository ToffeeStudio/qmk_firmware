// --- Core QMK Includes ---
#include "display/animation.h"
#include "display/ui.h"
#include "display/cdc_handler.h"
#include "lighting/lighting.h"
#include "lighting/groups.h"
#include "animations/manager.h"
#include "display/wpm_indicator.h"
#include "quantum.h" // Includes core QMK functionality, ChibiOS, config files etc.
#include "rgb_matrix.h"
#include "gpio.h"
#include "print.h"   // For uprintf
#include "ch.h"

// --- Feature Includes ---
bool process_record_kb(uint16_t keycode, keyrecord_t *record) {
    if (record->event.pressed) lighting_badge_keypress();
    return process_record_user(keycode, record);
}

#include <stdint.h>
#include <stdbool.h>
#include <string.h> // For memset, strlen etc. <--- Added/Ensured this include

#ifdef QUANTUM_PAINTER_ENABLE
#include "qp.h"               // Quantum Painter core
#include "qp_lvgl.h"          // Quantum Painter LVGL integration
#include "lvgl.h"             // LVGL library itself
#include "qp_gc9107.h"        // Specific driver for GC9107
// Include pre-compiled graphics resources if you have/use them elsewhere
// #include "graphics/thintel15.qff.c"
// #include "graphics/Crimson_Light.c"
#endif // QUANTUM_PAINTER_ENABLE

#ifdef LITTLEFS_ENABLE
#include "lfs.h"          // LittleFS core
#include "file_system.h"  // QMK helpers for LFS (rp2040_mount_lfs etc.)
#endif // LITTLEFS_ENABLE

#ifdef VIA_ENABLE // Include Raw HID header only if VIA is enabled (as it's called from via command)
#include "rawhid/module_raw_hid.h" // Your custom Raw HID parser header
#endif // VIA_ENABLE
#include "persistence.h"

#include "virtser.h"                // For virtser_recv, virtser_send

// --- Include the header defining the global `lfs` object ---
#include "module.h" // Assumes `lfs_t lfs;` is declared here or in a common header included by module.h


// =========================================================================
//           PERSISTENCE PROOF OF CONCEPT (POC) -- START
// =========================================================================

// 1. Define the simple data structure we want to save and load.
typedef struct {
    uint32_t boot_count;
    char     message[64];
} poc_data_t;

// 2. This is the main function for our test.
void run_persistence_poc(void) {
    const char* poc_filepath = "/poc_test.bin";
    poc_data_t data_to_test;
    int lfs_err;

    uprintf("\n--- Running Persistence POC ---\n");

    // 3. Attempt to open the test file for reading.
    lfs_file_t file;
    lfs_err = lfs_file_open(&lfs, &file, poc_filepath, LFS_O_RDONLY);

    if (lfs_err < 0) {
        // 4. FILE NOT FOUND (FIRST RUN): The file doesn't exist.
        uprintf("POC: File '%s' not found. This must be the first run.\n", poc_filepath);
        uprintf("POC: Creating file with default values.\n");

        // Create the default data.
        data_to_test.boot_count = 1;
        snprintf(data_to_test.message, sizeof(data_to_test.message), "Hello from Flash! This is the first boot.");

    } else {
        // 5. FILE FOUND (SUBSEQUENT RUNS): The file exists.
        uprintf("POC: File '%s' found. Loading existing data.\n", poc_filepath);

        // Read the data from the file into our struct.
        lfs_ssize_t bytes_read = lfs_file_read(&lfs, &file, &data_to_test, sizeof(poc_data_t));
        lfs_file_close(&lfs, &file); // Close the file after reading.

        if (bytes_read == sizeof(poc_data_t)) {
            // Print the values we just loaded.
            uprintf("POC: >> LOADED Boot Count: %lu\n", data_to_test.boot_count);
            uprintf("POC: >> LOADED Message: '%s'\n", data_to_test.message);

            // Now, modify the data for the *next* boot.
            data_to_test.boot_count++; // Increment the counter.
            snprintf(data_to_test.message, sizeof(data_to_test.message), "This is boot number %lu.", data_to_test.boot_count);

        } else {
            uprintf("POC: ERROR! Read %ld bytes, but expected %u. Using defaults.\n", bytes_read, sizeof(poc_data_t));
            // In case of a corrupted file, reset to defaults.
            data_to_test.boot_count = 1;
            snprintf(data_to_test.message, sizeof(data_to_test.message), "File was corrupt, starting over.");
        }
    }

    // 6. SAVE THE DATA: Whether it's the first run or a subsequent run,
    // we now save the (potentially modified) data back to the file.
    uprintf("POC: Saving data for next boot...\n");
    uprintf("POC: << SAVING Boot Count: %lu\n", data_to_test.boot_count);
    uprintf("POC: << SAVING Message: '%s'\n", data_to_test.message);

    // Open the file in write mode. LFS_O_TRUNC clears the file before writing.
    lfs_err = lfs_file_open(&lfs, &file, poc_filepath, LFS_O_WRONLY | LFS_O_CREAT | LFS_O_TRUNC);
    if (lfs_err < 0) {
        uprintf("POC: FATAL! Failed to open file for writing. Error: %d\n", lfs_err);
    } else {
        lfs_ssize_t bytes_written = lfs_file_write(&lfs, &file, &data_to_test, sizeof(poc_data_t));
        lfs_file_close(&lfs, &file); // Always close the file.

        if (bytes_written != sizeof(poc_data_t)) {
            uprintf("POC: FATAL! Failed to write all data. Wrote %ld bytes.\n", bytes_written);
        } else {
            uprintf("POC: Save successful.\n");
        }
    }
    uprintf("--- Persistence POC Finished ---\n\n");
}
// =========================================================================
//           PERSISTENCE PROOF OF CONCEPT (POC) -- END
// =========================================================================


// =========================================================================
// Initialization and Other Callbacks
// =========================================================================

void board_init(void) {
    // Keep this minimal if keyboard_post_init_kb handles major init
    uprintf("board_init() called.\n");
}

bool rgb_matrix_indicators_user(void) {
    lighting_task();
    return false; // Return false to prevent QMK from running its own animations.
}

#ifndef MODULE_LED_DISCOVERY
typedef enum {
    SCREEN_RECOVERY_IDLE = 0,
    SCREEN_RECOVERY_WAKE_RETRY,
    SCREEN_RECOVERY_FULL_REINIT,
    SCREEN_RECOVERY_DONE,
} screen_recovery_phase_t;

static uint32_t screen_recovery_timer = 0;
static screen_recovery_phase_t screen_recovery_phase = SCREEN_RECOVERY_IDLE;
#endif

void matrix_scan_user(void) {
#ifdef MODULE_LED_DISCOVERY
    if (g_underglow_config.current_animation_id >= MODULE_QMK_FIRST) module_rgblight_tick();
#else
    static uint32_t wpm_timer = 0;
    if (timer_elapsed32(wpm_timer) > 25) {
        wpm_timer = timer_read32();
        wpm_indicator_task();
    }

    if (screen_recovery_phase == SCREEN_RECOVERY_WAKE_RETRY && timer_elapsed32(screen_recovery_timer) > 1000) {
        ui_retry_wake_tail();
        screen_recovery_timer = timer_read32();
        screen_recovery_phase = SCREEN_RECOVERY_FULL_REINIT;
    }

    if (screen_recovery_phase == SCREEN_RECOVERY_FULL_REINIT && timer_elapsed32(screen_recovery_timer) > 4000) {
        ui_reinit_display();
        screen_recovery_phase = SCREEN_RECOVERY_DONE;
    }
#endif
}

void keyboard_post_init_kb(void) {
#ifdef MODULE_LED_DISCOVERY
    // Screenless lighting restores its EEPROM settings without the legacy filesystem.
    lighting_init();
    keyboard_post_init_user();
    uprintf("Screenless lighting/discovery ready: %u addresses\n", RGB_MATRIX_LED_COUNT);
    return;
#endif
    chThdSleepMilliseconds(3000);
    uprintf("keyboard_post_init_kb called.\n");

    // 1) Mount LFS here:
    uprintf("Mounting LFS...\n");
    int err = rp2040_mount_lfs(&lfs);
    if (err < 0) {
         uprintf("LFS mount failed: %d. Trying to format...\n", err);
         err = rp2040_format_lfs(&lfs); // Try formatting
         if (err < 0) {
              uprintf("LFS format failed: %d\n", err);
         } else {
              err = rp2040_mount_lfs(&lfs); // Try mount again
              if (err < 0) {
                   uprintf("LFS mount failed AFTER format: %d\n", err);
              } else {
                   uprintf("LFS mounted successfully after format.\n");
              }
         }
    } else {
        uprintf("LFS mounted successfully.\n");
        run_persistence_poc();
    }

    // 2) Optional debug prints for space:
    lfs_ssize_t used_blocks = lfs_fs_size(&lfs);
    if(used_blocks >= 0) {
        uprintf("LFS used blocks at boot: %ld\n", used_blocks);
        // Use literal value for reservation KB from rules.mk if PICO_FLASH_SIZE_BYTES is standard
        #ifndef FLASH_RESERVATION_KB
        #define FLASH_RESERVATION_KB 1024 // Default if not in rules.mk
        #warning "FLASH_RESERVATION_KB not defined in rules.mk, using default 1024"
        #endif
        #ifndef PICO_FLASH_SIZE_BYTES
        #define PICO_FLASH_SIZE_BYTES (2 * 1024 * 1024) // Default Pico size if not defined
        #warning "PICO_FLASH_SIZE_BYTES not defined, using default 2MB"
        #endif
        // Calculate total LFS size: Total Flash - Bootloader (assume standard size?) - Code/Firmware (hard to know exactly) - Reservation
        // Simplification: Assume LFS partition starts after reservation
        // WARNING: This calculation is a rough estimate!
        uint32_t lfs_partition_bytes = PICO_FLASH_SIZE_BYTES - (FLASH_RESERVATION_KB * 1024);
        uint32_t lfs_block_size = 4096; // Common LFS block size for RP2040 SPI flash
        if(lfs.cfg) { // Use configured block size if available
             lfs_block_size = lfs.cfg->block_size;
        }
        uint32_t total_blocks = lfs_partition_bytes / lfs_block_size;

        uprintf("Estimated total LFS blocks: %lu (based on %lu KB reservation and %lu byte blocks)\n", total_blocks, (unsigned long)FLASH_RESERVATION_KB, (unsigned long)lfs_block_size);
        uint32_t free_blocks  = (used_blocks < total_blocks) ? (total_blocks - (uint32_t)used_blocks) : 0;
        uprintf("Estimated free space: %lu blocks => %lu bytes\n", free_blocks, free_blocks * lfs_block_size);
    } else {
         uprintf("Error getting LFS size: %ld\n", used_blocks);
    }

    lighting_init();

#if defined(QUANTUM_PAINTER_ENABLE) && !defined(MODULE_LED_DISCOVERY)
    // 3) Initialize your display hardware and QP/LVGL
    uprintf("Initializing display hardware...\n");
    setPinOutputPushPull(0); // GP0
    writePinHigh(0);         // Turn backlight on
    ui_init();                         // Initialize QP/LVGL etc. which calls draw_gradient
    screen_recovery_timer = timer_read32();
    screen_recovery_phase = SCREEN_RECOVERY_WAKE_RETRY;
    uprintf("Display initialized.\n");
#endif // QUANTUM_PAINTER_ENABLE

    wpm_indicator_init();
    animation_init();

    // --- Initialize CDC Receive State ---
    #if defined(VIRTSER_ENABLE) && defined(LITTLEFS_ENABLE) // <--- Use the new CDC logic condition
    uprintf("Initializing CDC Receive State...\n");
    cdc_handler_init(); // <--- Use the reset function to ensure clean start
    #endif

    load_display_state();
    load_underglow_config();

    // 4) Call the default post-init user function if it exists
    keyboard_post_init_user(); // Weakly defined, safe to call
    uprintf("keyboard_post_init_kb finished.\n");
}

// This function handles Raw HID commands coming *from Via*
void via_custom_value_command_kb(uint8_t *data, uint8_t length) {
    uprintf("via_custom_value_command_kb called, length %d\n", length);

    // All custom commands are now handled by the unified parser
    int hid_err = module_raw_hid_parse_packet(data, length);
    if (hid_err < 0) {
        uprintf("Error parsing Raw HID packet via VIA: %d\n", hid_err);
    }
}
