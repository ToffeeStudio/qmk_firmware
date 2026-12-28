#!/bin/sh
# Host-only tests; no USB access or firmware flashing.
set -eu
module_dir=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
test_dir=$(mktemp -d /tmp/toffee-lighting-host.XXXXXX)
cd "$module_dir"
clang -std=c11 -O1 -g -fsanitize=address,undefined -DMODULE_LIGHTING_HOST_TEST \
  -DPICO_FLASH_SIZE_BYTES=16777216 -I tools/tests/include \
  tools/tests/storage_test.c -o "$test_dir/storage"
"$test_dir/storage"
# Compile the production lighting handlers and complete dispatcher verbatim.
# Uninitialized legacy display/filesystem adapters are traps in parser_test.c.
sed -n '/^static int parse_set_animation(/,$p' rawhid/module_raw_hid.c > "$test_dir/module_parser.inc"
test -s "$test_dir/module_parser.inc"
clang -std=c11 -O1 -g -fsanitize=address,undefined -DMODULE_EDITION=1 -DMODULE_LED_DISCOVERY \
  -I tools/tests/include -I ../../../tmk_core/protocol -I . -I "$test_dir" tools/tests/groups_test.c lighting/groups.c lighting/lighting.c \
  lighting/power.c lighting/power_profile.c -o "$test_dir/groups"
"$test_dir/groups"
clang -std=c11 -O1 -g -fsanitize=address,undefined -DMODULE_EDITION=2 -DMODULE_LED_DISCOVERY -DMODULE_USB_500MA \
  -I tools/tests/include -I ../../../tmk_core/protocol -I . -I "$test_dir" tools/tests/groups_test.c lighting/groups.c lighting/lighting.c \
  lighting/power.c lighting/power_profile.c -o "$test_dir/usb-500ma-groups"
"$test_dir/usb-500ma-groups"
clang -std=c11 -O1 -g -fsanitize=address,undefined -DMODULE_EDITION=3 -DMODULE_LED_DISCOVERY -DMODULE_CURRENT_UNLIMITED \
  -I tools/tests/include -I ../../../tmk_core/protocol -I . -I "$test_dir" tools/tests/groups_test.c lighting/groups.c lighting/lighting.c \
  lighting/power.c lighting/power_profile.c -o "$test_dir/current-unlimited-groups"
"$test_dir/current-unlimited-groups"
clang -std=c11 -O1 -g -fsanitize=address,undefined -DMODULE_LED_DISCOVERY \
  -DMODULE_EXTENSIVE_TEST -DMODULE_TEST_BUILD_ID=0x26100202 \
  -I tools/tests/include -I ../../../tmk_core/protocol -I . -I "$test_dir" tools/tests/groups_test.c \
  lighting/groups.c lighting/lighting.c lighting/test_mode.c lighting/power.c lighting/power_profile.c -o "$test_dir/temporary"
"$test_dir/temporary"
clang -std=c11 -O1 -g -fsanitize=address,undefined -DMODULE_LED_DISCOVERY \
  -DMODULE_EXTENSIVE_TEST -DMODULE_POWER_CALIBRATION -DMODULE_TEST_BUILD_ID=0x26100407 \
  -I tools/tests/include -I ../../../tmk_core/protocol -I . -I "$test_dir" tools/tests/groups_test.c \
  lighting/groups.c lighting/lighting.c lighting/test_mode.c lighting/power.c lighting/power_profile.c -o "$test_dir/calibration-groups"
"$test_dir/calibration-groups"
clang -std=c11 -O1 -g -fsanitize=address,undefined -DMODULE_LED_DISCOVERY \
  -DMODULE_EXTENSIVE_TEST -DMODULE_POWER_CALIBRATION -DMODULE_MANUAL_MEASUREMENT -DMODULE_TEST_BUILD_ID=0x26122801 \
  -I tools/tests/include -I ../../../tmk_core/protocol -I . -I "$test_dir" tools/tests/groups_test.c \
  lighting/groups.c lighting/lighting.c lighting/test_mode.c lighting/power.c lighting/power_profile.c -o "$test_dir/manual-groups"
"$test_dir/manual-groups"
# Compile the actual rear persistence functions, excluding unrelated display I/O.
sed -n '/^extern animation_t\* underglow_animations\[\];/,$p' persistence.c > "$test_dir/module_persistence.inc"
test -s "$test_dir/module_persistence.inc"
for mode in production temporary current-unlimited usb-500ma manual; do
  mode_define=""
  if [ "$mode" = temporary ]; then mode_define="-DMODULE_EXTENSIVE_TEST"; fi
  if [ "$mode" = current-unlimited ]; then mode_define="-DMODULE_CURRENT_UNLIMITED"; fi
  if [ "$mode" = usb-500ma ]; then mode_define="-DMODULE_USB_500MA"; fi
  if [ "$mode" = manual ]; then mode_define="-DMODULE_EXTENSIVE_TEST -DMODULE_POWER_CALIBRATION -DMODULE_MANUAL_MEASUREMENT"; fi
  clang -std=c11 -O1 -g -fsanitize=address,undefined -DMODULE_LED_DISCOVERY $mode_define \
    -I tools/tests/include -I . -I "$test_dir" tools/tests/underglow_persistence_test.c \
    -o "$test_dir/rear-$mode"
  "$test_dir/rear-$mode"
done
printf 'Test executables retained at %s\n' "$test_dir"
for profile in production usb-500ma synthetic calibration manual current-unlimited; do
  profile_sources="lighting/power_profile.c"
  profile_define=""
  if [ "$profile" = usb-500ma ]; then profile_define="-DMODULE_USB_500MA"; fi
  if [ "$profile" = current-unlimited ]; then profile_define="-DMODULE_CURRENT_UNLIMITED"; fi
  if [ "$profile" = synthetic ]; then
    profile_sources=""
    profile_define="-DPOWER_TEST_PROFILE"
  fi
  if [ "$profile" = calibration ]; then
    profile_define="-DMODULE_EXTENSIVE_TEST -DMODULE_POWER_CALIBRATION"
  fi
  if [ "$profile" = manual ]; then
    profile_define="-DMODULE_EXTENSIVE_TEST -DMODULE_POWER_CALIBRATION -DMODULE_MANUAL_MEASUREMENT"
  fi
  clang -std=c11 -O1 -g -fsanitize=address,undefined $profile_define \
    -I tools/tests/include -I ../../../tmk_core/protocol -I . \
    tools/tests/power_test.c lighting/power.c lighting/power_driver.c $profile_sources \
    -o "$test_dir/power-$profile"
  "$test_dir/power-$profile"
done
