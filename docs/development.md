# Development

Everything builds with [PlatformIO](https://platformio.org/); versions of the
platform and every library are pinned in `platformio.ini`.

```sh
pip install platformio==6.1.18
pio test -e native          # unit tests for lib/core (no hardware)
pio test -e native_ui       # UI tests: real screens, simulated touch (no hardware)
pio run -e cyd              # firmware for the single-USB 2.8" CYD (ILI9341); other envs in docs/boards.md
pio run -e cyd -t upload    # flash over USB
pio device monitor          # serial log, 115200 baud
```

## Layout

| Path | What |
|---|---|
| `lib/core/` | Board-independent logic: feed parser, config, schedule, poll timing, touch calibration, rotation. Plain C++17 + ArduinoJson; unit-tested on the host. |
| `lib/ui/` | LVGL 9 user interface. Talks to the app only through `ui::Model` (state in) and `ui::Callbacks` (actions out), so it also runs in the simulator. |
| `src/board.h`, `src/board_sunton.cpp`, `src/board_profiles.h` | Board layer for the whole CYD family: one profile per board (panel, touch, pins), picked by a `BOARD_*` build flag. |
| `src/` | Firmware: Wi-Fi manager, background HTTPS fetcher, config store (SD + NVS), SD firmware update, app loop. |
| `src/sim/` | Host renderer: draws every screen with fake data at every CYD resolution (240×320, 320×480, 480×480, both orientations). |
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

## CI

Every PR runs both test suites first. Only if they pass does it build all 9
boards. The firmware is attached to the workflow run as `firmware-<board>`, and
all together as `all-boards`. `main` requires the **CI passed** check, which
fails unless every job succeeded.

CI has no hardware: see [hardware testing](hardware-testing.md).

## Station feed

`https://wa0rc.org/api/status`, parsed in `lib/core/src/feed.cpp`. Per station:

| Field | Use |
|---|---|
| `state`, `detail` | Badge and text on both screens. |
| `dashboard` | Detail screen: QR code and address. `http(s)` only, up to 128 characters. |
| `reason` | Detail screen: why the status is unavailable. Optional. |
| `info` | Detail screen: extra rows. Optional; the feed doesn't send it yet (issue #9). |

```json
"info": [
  { "label": "Internet gateway", "value": "Online" },
  { "label": "Last key-up", "at": "2026-12-19T00:38:00Z" }
]
```

`value` is shown as is; `at` is shown as an age that keeps counting. Up to 8
rows are used, with labels cut at 32 bytes and values at 64. Bad rows are
skipped and never affect the station's state.

## Adding a board

See [boards.md](boards.md#adding-a-board). Profiles live in `src/board_profiles.h`.
The SenseCAP Indicator D1 isn't a CYD: its SD slot is on the RP2040, so it
needs its own board file and a config bridge (issue #1, C6).

## Root certificates

`include/ca_bundle.h` is generated: `pip install certifi cryptography && python3 tools/gen_ca_bundle.py`.
