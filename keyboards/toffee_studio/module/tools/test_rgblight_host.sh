#!/bin/sh
# GNU C is required for the nested functions in QMK Twinkle.
set -eu
cd "$(dirname "$0")/.."
cc=${1:?Pass a GNU C compiler, e.g. gcc-15}
set --
if [ "$(uname -s)" = Darwin ]; then
    sdk=$(xcrun --show-sdk-path)
    set -- -isysroot "$sdk" -nostdinc -isystem "$("$cc" -print-file-name=include)" -isystem "$sdk/usr/include"
fi
work=$(mktemp -d /tmp/toffee-rgblight.XXXXXX)
trap 'rm -rf "$work"' EXIT
# Only hardware dependencies are stubbed. Compile the actual QMK timers,
# animation engine, LED tables and HSV conversion.
cat > "$work/progmem.h" <<'END'
#pragma once
#define PROGMEM
#define pgm_read_byte(p) (*(p))
#define pgm_read_word(p) (*(p))
END
cat > "$work/sync_timer.h" <<'END'
#include <stdint.h>
uint16_t sync_timer_read(void);
#define timer_expired(now, deadline) ((int16_t)((now) - (deadline)) >= 0)
END
cat > "$work/debug.h" <<'END'
#define dprintf(...) ((void)0)
END
cat > "$work/util.h" <<'END'
#pragma once
#define qadd8(a,b) MIN((a)+(b),255)
#define qsub8(a,b) MAX((a)-(b),0)
END
cat > "$work/ws2812.h" <<'END'
void ws2812_setleds(rgb_led_t *pixels, uint16_t count);
END
cat > "$work/eeconfig.h" <<'END'
#include <stdlib.h>
#define eeconfig_is_enabled() true
#define eeconfig_init() abort()
END
"$cc" "$@" -std=gnu11 -O2 -Wall -ftrapv -DUSE_CIE1931_CURVE -I"$work" -Itools/tests/include \
  -I../../../quantum/rgblight -I../../../quantum -I. \
  tools/tests/rgblight_test.c animations/qmk_underglow.c ../../../quantum/color.c \
  ../../../quantum/led_tables.c -o "$work/check"
"$work/check"
