#pragma once

// Stable IDs returned by 0x85. Zero is reserved for older and measurement images.
// QMK's hue circle spans 0..255. Only used when there is no saved zone.
#if MODULE_EDITION == 1 // White, Natural Crystal
#    define MODULE_BLUE_HUE 143
#    define MODULE_BLUE_SAT 54
#elif MODULE_EDITION == 2 // Blue, Grey Cat's Eye
#    define MODULE_BLUE_HUE 148
#    define MODULE_BLUE_SAT 144
#elif MODULE_EDITION == 3 // Black, Black Glass
#    define MODULE_BLUE_HUE 158
#    define MODULE_BLUE_SAT 224
#else
#    error "Set MODULE_EDITION=1 (white), 2 (blue), or 3 (black)"
#endif
