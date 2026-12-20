# Development

Everything builds with [PlatformIO](https://platformio.org/); versions of the
platform and every library are pinned in `platformio.ini`.

```sh
pip install platformio==6.1.18
pio test -e native          # unit tests for lib/core (no hardware)
pio run -e cyd              # firmware for the single-USB CYD (ILI9341)
pio run -e cyd -t upload    # flash over USB
pio device monitor          # serial log, 115200 baud
```

## Layout

| Path | What |
|---|---|
| `lib/core/` | Board-independent logic: feed parser, config, schedule, poll timing, touch calibration, rotation. Plain C++17 + ArduinoJson; unit-tested on the host. |
| `lib/ui/` | LVGL 9 user interface. Talks to the app only through `ui::Model` (state in) and `ui::Callbacks` (actions out), so it also runs in the simulator. |
| `src/board.h`, `src/board_*.cpp` | Board layer: panel, touch, backlight, LED, SD pins. One file per board, picked by a `BOARD_*` build flag. |
| `src/` | Firmware: Wi-Fi manager, background HTTPS fetcher, config store (SD + NVS), SD firmware update, app loop. |
| `src/sim/` | Host renderer: draws every screen with fake data at 320×240, 240×320 and 480×480. |
| `include/` | `lv_conf.h`, generated `ca_bundle.h`, `version.h`. |
| `tools/` | CA bundle generator, factory-image merge step, screenshot helpers. |

## Screenshots without hardware

```sh
pio run -e sim
mkdir -p shots && .pio/build/sim/program shots
python3 tools/ppm2png.py shots          # needs Pillow
python3 tools/contact_sheet.py shots cyd-landscape- sheet.png
```

CI uploads the same screenshots as the `ui-screenshots` artifact on every PR.

## Adding a board

1. Add `src/board_<name>.cpp` implementing `board.h`, guarded by `BOARD_<NAME>`.
2. Add an `[env:<name>]` to `platformio.ini` with the flag.
3. Nothing in `lib/` or the app changes. The SenseCAP D1 is the planned second
   board; its SD slot hangs off the RP2040, so its config store needs a small
   bridge (see issue #1, C6).

## Root certificates

`include/ca_bundle.h` is generated: `pip install certifi && python3 tools/gen_ca_bundle.py`.
