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

### Vertical (240×320)

| Stations OK | Mixed states | Feed down | Wi-Fi setup | Settings |
|---|---|---|---|---|
| ![Main screen, all on air](docs/images/cyd-portrait-01-main-ok.png) | ![Degraded, off air, maintenance](docs/images/cyd-portrait-02-main-mixed.png) | ![NO DATA panel](docs/images/cyd-portrait-03-main-nodata.png) | ![Wi-Fi network list](docs/images/cyd-portrait-06-wifi-list.png) | ![Settings](docs/images/cyd-portrait-05-settings.png) |

Regenerate with `pio run -e sim && .pio/build/sim/program shots && python3 tools/ppm2png.py shots`
(see [Development](docs/development.md)).

## Hardware

| Board | Status |
|---|---|
| ESP32-2432S028R "Cheap Yellow Display" (2.8" 320×240, ILI9341, resistive touch, microSD) | first target (`cyd`, `cyd2usb`) |
| Seeed SenseCAP Indicator D1 (4" 480×480) | planned; the UI already lays out at 480×480 |

## Features

- **Managed fully offline.** No web UI, no network firmware updates, no inbound
  connections (the building's guest Wi-Fi isolates clients). Settings are made
  on screen or in `/wa0rc/config.json` on the SD card;
  firmware updates go over USB or as `/wa0rc/firmware.bin` on the card.
- **On-screen Wi-Fi setup:** scan, pick, type the password on the touch
  keyboard, test, save. Several networks in priority order.
- **Four orientations**, cycled with the ⟳ button; the layout adapts to
  portrait and landscape.
- **Screen schedule:** backlight on 07:00–18:00 Mon–Fri (configurable,
  DST-aware), off otherwise; no touch needed. The layout shifts a few pixels
  every hour against image retention.
- Certificate-checked HTTPS, with a fallback clock source when NTP is blocked.

## Docs

- [Flashing and updating](docs/flashing.md)
- [Configuration](docs/configuration.md) · [`config.example.json`](config.example.json)
- [Development](docs/development.md)

## License

MIT, see [LICENSE](LICENSE).
