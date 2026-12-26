# desktopStationMonitor

A small always-on Wi-Fi desk display that shows the health of the WA0RC
repeater stations at a glance. It reads the public station feed at
<https://wa0rc.org/api/status> (built from the grafana.wa0rc.org public
dashboards) and shows one row per station:

- a coloured badge: **ON AIR** (green), **DEGRADED** (amber), **OFF AIR** (red),
  **MAINT** (blue), **UNKNOWN** (grey);
- the call sign, mode and the feed's detail line;
- Wi-Fi status, when the data last updated, when it updates next, and a
  **Refresh** button.

When the data can't be trusted (fetches failing, or the feed itself has
stopped updating for 10 minutes) the station rows are replaced by a grey
**NO DATA** panel, so a dead feed never looks like a dead station.

## Screens

Rendered by the host simulator (`env:sim`) with sample data; the ⟳ button
switches between all four orientations.

### Horizontal (320×240)

| Stations OK | Mixed states | Feed down |
|---|---|---|
| ![Main screen, all on air](docs/images/cyd-landscape-01-main-ok.png) | ![Degraded, off air, maintenance](docs/images/cyd-landscape-02-main-mixed.png) | ![NO DATA panel](docs/images/cyd-landscape-03-main-nodata.png) |

| Wi-Fi setup | Password entry |
|---|---|
| ![Wi-Fi network list](docs/images/cyd-landscape-06-wifi-list.png) | ![On-screen keyboard](docs/images/cyd-landscape-07-wifi-password.png) |

| SD card | Format confirmation |
|---|---|
| ![SD card screen](docs/images/cyd-landscape-10-sd-info.png) | ![Erase confirmation, hold 3 s](docs/images/cyd-landscape-11-sd-modal.png) |

Tap a station for its details and a QR code that opens its status page on a phone:

![Station details](docs/images/cyd-landscape-16-station-today.png)

### Vertical (240×320)

| Stations OK | Mixed states | Feed down | Wi-Fi setup | Settings |
|---|---|---|---|---|
| ![Main screen, all on air](docs/images/cyd-portrait-01-main-ok.png) | ![Degraded, off air, maintenance](docs/images/cyd-portrait-02-main-mixed.png) | ![NO DATA panel](docs/images/cyd-portrait-03-main-nodata.png) | ![Wi-Fi network list](docs/images/cyd-portrait-06-wifi-list.png) | ![Settings](docs/images/cyd-portrait-05-settings.png) |

### Larger boards

| 3.5" horizontal (480×320) | 3.5" vertical (320×480) | 4.0" (480×480) | 4.0" mixed states |
|---|---|---|---|
| ![3.5 inch horizontal](docs/images/cyd35-landscape-01-main-ok.png) | ![3.5 inch vertical](docs/images/cyd35-portrait-01-main-ok.png) | ![4.0 inch](docs/images/cyd40-01-main-ok.png) | ![4.0 inch mixed](docs/images/cyd40-02-main-mixed.png) |

Regenerate with `pio run -e sim && .pio/build/sim/program shots && python3 tools/ppm2png.py shots`
(see [Development](docs/development.md)).

## Hardware

Builds for every size of the Sunton "Cheap Yellow Display" family. The full
catalog, with pins, panels and touch controllers, is in [docs/boards.md](docs/boards.md).

| Size | Model | Resolution | Touch | Build env |
|---|---|---|---|---|
| 2.4" | ESP32-2432S024R / C | 240×320 | resistive / capacitive | `cyd24r` / `cyd24c` |
| 2.8" | ESP32-2432S028R (1 USB port) | 240×320 | resistive | `cyd` |
| 2.8" | ESP32-2432S028R v3 (2 USB ports) | 240×320 | resistive | `cyd2usb` |
| 3.2" | ESP32-2432S032R / C | 240×320 | resistive / capacitive | `cyd32r` / `cyd32c` |
| 3.5" | ESP32-3248S035R / C | 320×480 | resistive / capacitive | `cyd35r` / `cyd35c` |
| 4.0" | ESP32-4848S040C (ESP32-S3) | 480×480 | capacitive | `cyd40c` |

Only the 2.8" two-USB board (`cyd2usb`) is tested on hardware. The others build
in CI but haven't been run on a real board; see
[hardware testing](docs/hardware-testing.md).

## Features

- **Managed fully offline.** No web UI, no network firmware updates, no inbound
  connections (the building's guest Wi-Fi isolates clients). Settings are made
  on screen or in `/wa0rc/config.json` on the SD card;
  firmware updates go over USB or as `/wa0rc/firmware.bin` on the card.
- **On-screen Wi-Fi setup:** scan, pick, type the password on the touch
  keyboard, test, save. Several networks in priority order.
- **Display & timing on screen:** brightness, schedule on/off, screensaver
  timing and style, the dark refresh, fetch interval and when data counts as
  stale, with − / + buttons under Settings. No SD card or computer needed.
- **Local and UTC time** side by side in the top bar.
- **How long and how it went:** once the monitor has seen a station change
  state, its row shows how long it has been in the new state (`for 3 h`).
  Until then it shows nothing, since the only age it knows is its own uptime.
  A strip along the bottom of its row shows the last 24 hours
  (green on air, amber degraded, red off air, blue maintenance, dark = no
  data), oldest on the left. Even a 5-minute outage shows. The monitor keeps
  this itself from its fetches, in memory: a restart starts it over.
- **Station details:** tap a station to see its full status, since when it has
  been in that state, a larger 24-hour strip, the data's age and a QR code for
  its public status page.
- **Four orientations**, cycled with the ⟳ button; the layout adapts to
  portrait and landscape.
- **Screen schedule:** backlight on 07:00–18:00 Mon–Fri (configurable,
  DST-aware), no touch needed. At other times it turns off after 15 minutes
  without a touch, and a touch turns it back on.
- **Image-retention care:** the layout drifts a pixel at a time, a
  screensaver runs for a minute every 30 quiet minutes (tap to dismiss), and
  outside the schedule the panel exercises its pixels in the dark, then sleeps.
- Certificate-checked HTTPS, with a fallback clock source when NTP is blocked.

## Docs

- [Flashing and updating](docs/flashing.md)
- [Configuration](docs/configuration.md) · [`config.example.json`](config.example.json)
- [Development](docs/development.md) · [Hardware testing](docs/hardware-testing.md)

## License

MIT, see [LICENSE](LICENSE).
