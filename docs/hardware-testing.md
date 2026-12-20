# Hardware testing

CI runs the tests on a PC and builds every board, but it can't run the firmware.
**`cyd2usb` is the only board available for testing.** Everything else is
build-only: it compiles, and nobody has confirmed that it works.

| Build | Board | Status |
|---|---|---|
| `cyd2usb` | 2.8" ESP32-2432S028R v3 (two USB ports) | **Tested on hardware** |
| `cyd` | 2.8" ESP32-2432S028R v1/v2 (one USB port) | Build only |
| `cyd24r`, `cyd24c` | 2.4" | Build only |
| `cyd32r`, `cyd32c` | 3.2" | Build only |
| `cyd35r`, `cyd35c` | 3.5" | Build only |
| `cyd40c` | 4.0" ESP32-S3 | Build only |

## Smoke test on the board

Before merging a firmware change, with Wi-Fi already set up on the board:

```sh
pio run -e cyd2usb -t upload
~/.platformio/penv/bin/python tools/hw_smoke.py
```

For a release, or a change to Wi-Fi, fetching or memory use, run it for an hour:
`tools/hw_smoke.py --fetches 60`.

It restarts the board and passes after two good feed fetches. It fails on a
crash, an unexpected restart, a failed fetch or an SD card write error.

Check by hand what it can't see: the picture and colours, touch accuracy, and
the screen turning off when idle and waking on touch.
