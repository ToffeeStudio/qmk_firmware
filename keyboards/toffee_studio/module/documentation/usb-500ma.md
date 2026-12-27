# Firmware option for 500 mA USB ports

From the firmware root, build the local candidate without flashing.

```sh
make toffee_studio/module:via -j1 MODULE_USB_500MA=yes
```

**Profile 17 caps estimated whole-board current at 485 mA.** The fitted
75 mA baseline leaves 410 mA for LEDs. The 15 mA difference from 500 mA
is already in the choice of 485 mA. No second margin is subtracted.

The final-output limiter rescales the front and badge channels to 190/255
and applies a shared multiplier across all zones. It rounds drive down and
estimated current up. The profile retains lighting v3 with the 43-entry
RGBLight menu, saved preferences, the 1000 ms dark window and 1000 ms fade,
and both-Shift rescue. It cannot be combined with unlimited or test modes.

The estimate uses the same repaired PCB-B coefficients as profiles 13 and 14.
It cannot enforce a physical USB current ceiling. The 15 mA allowance is
smaller than some recorded errors. The [offline comparison](../../../../../AUTORESEARCH/2026-12-27%20Module%20RGBLight/current-replay/README.md)
details the measurements and remaining hardware checks.

The default build remains Normal 13 at 940 mA. Profile 15 identifies the
earlier 450 mA USB release. Profile 16 belongs to the desktop experiment.
The web updater distinguishes the USB revisions during recovery and checks
the matching limit, baseline, margin, front/badge cap and lighting capabilities.

## Host regression

```sh
sh keyboards/toffee_studio/module/tools/test_lighting_host.sh
sh keyboards/toffee_studio/module/tools/test_rgblight_host.sh gcc-15
```

Tests cover the 410 mA LED boundary, mixed output frames and telemetry,
startup, persistence, parser, rescue and all rear modes. Physical checks of
the 485 mA setting and the affected ports are pending.
