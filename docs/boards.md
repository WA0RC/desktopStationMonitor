# Supported boards: the "Cheap Yellow Display" family

The CYD boards are made by Sunton (sold as Sunton, Guition, DIYmalls and
others). The model number tells you what you have:

`ESP32-WWHHSddd[X]`

- `WWHH` = resolution: 2432 = 240×320, 3248 = 320×480, 4848 = 480×480.
- `ddd` = diagonal: 024 = 2.4", 028 = 2.8", 032 = 3.2", 035 = 3.5", 040 = 4.0".
- `X` = touch: **R** resistive (XPT2046), **C** capacitive, **N** none.

## Catalog

| Size | Model | MCU / memory | Panel | Res. | Touch | USB | Backlight | Build env | Status |
|---|---|---|---|---|---|---|---|---|---|
| 2.4" | ESP32-2432S024R | ESP32-WROOM-32, 4 MB | ILI9341 TN (SPI) | 240×320 | Resistive XPT2046, shares display bus (CS 33, IRQ 36) | micro-USB | GPIO 27 | `cyd24r` | builds, untested |
| 2.4" | ESP32-2432S024C | ESP32-WROOM-32, 4 MB | ILI9341 TN (SPI) | 240×320 | Capacitive CST820, I2C SDA 33 / SCL 32, RST 25, INT 21, addr 0x15 | micro-USB | GPIO 27 | `cyd24c` | builds, untested |
| 2.8" | ESP32-2432S028R v1 / v2 | ESP32-WROOM-32, 4 MB | ILI9341 TN (SPI) | 240×320 | Resistive XPT2046 on its own pins (CLK 25, MOSI 32, MISO 39, CS 33, IRQ 36) | v1 micro-USB, v2 one USB-C | GPIO 21 | `cyd` | builds, **first hardware target** |
| 2.8" | ESP32-2432S028R v3 ("2-USB") | ESP32-WROOM-32, 4 MB | ST7789 (SPI) | 240×320 | Resistive XPT2046 on its own pins | micro-USB + USB-C | GPIO 21 | `cyd2usb` | builds, untested |
| 3.2" | ESP32-2432S032R | ESP32-WROOM-32, 4 MB | ST7789 IPS (SPI) | 240×320 | Resistive XPT2046, shares display bus | micro-USB | GPIO 27 | `cyd32r` | **tested on hardware** (display, touch, Wi-Fi) |
| 3.2" | ESP32-2432S032C | ESP32-WROOM-32, 4 MB | ST7789 IPS (SPI) | 240×320 | Capacitive GT911, I2C SDA 33 / SCL 32, RST 25, INT 21, addr 0x5D | micro-USB | GPIO 27 | `cyd32c` | builds, untested |
| 3.5" | ESP32-3248S035R | ESP32-WROOM-32, 4 MB | ST7796 (SPI) | 320×480 | Resistive XPT2046, shares display bus | micro-USB | GPIO 27 | `cyd35r` | builds, untested |
| 3.5" | ESP32-3248S035C | ESP32-WROOM-32, 4 MB | ST7796 (SPI) | 320×480 | Capacitive GT911, I2C SDA 33 / SCL 32 | micro-USB | GPIO 27 | `cyd35c` | builds, untested |
| 4.0" | ESP32-4848S040C (Guition) | **ESP32-S3**, 16 MB flash, 8 MB OPI PSRAM | ST7701 (16-bit RGB + 3-wire SPI init) | 480×480 | Capacitive GT911, I2C SDA 19 / SCL 45 | USB-C | GPIO 38 | `cyd40c` | builds, untested |

The N (no touch) versions work with the R/C build for the same size. Setup
then has to be done in `config.json` on the SD card, because there's no touch.

### Common to all ESP32 (non-S3) boards

| Function | Pins |
|---|---|
| Display SPI (HSPI) | SCLK 14, MOSI 13, MISO 12, DC 2, CS 15, no reset pin |
| microSD (VSPI) | SCK 18, MISO 19, MOSI 23, CS 5 |
| RGB LED (active low) | R 4, G 16, B 17 |
| Light sensor (LDR) | GPIO 34 (ADC) |
| Speaker amp | GPIO 26 (FM8002A), unused |
| BOOT button | GPIO 0 (hold at power-on to recalibrate touch) |

### ESP32-4848S040C details

- **RGB data:** B0–B4 = 4, 5, 6, 7, 15; G0–G5 = 8, 20, 3, 46, 9, 10; R0–R4 = 11, 12, 13, 14, 0.
- **Sync:** HSYNC 16, VSYNC 17, DE 18, PCLK 21 (12.5 MHz).
- **Panel init:** 3-wire SPI on CS 39, SCL 48, SDA 47. The ST7701 init table is LovyanGFX's `Panel_ST7701_guition_esp32_4848S040`.
- **microSD:** SCK 48, MOSI 47, MISO 41, CS 42 (**verify**). These share pins with the panel init bus, so the card is mounted after the display starts.
- **Power:** some versions have a mains supply and 1–3 relays. Those relay pins are shared with I2S audio (IO1, IO2, IO40), and neither is used here.

## Picking the right 2.8" build

| What you see on the board | Build |
|---|---|
| One micro-USB port, or one USB-C port | `cyd` |
| Two ports (micro-USB **and** USB-C) | `cyd2usb` |

If the picture looks like a photo negative, set `"invert": true` in
`config.json`. If red and blue are swapped, set `"bgr": true`. Panel batches
vary even within one model number.

## Touch

- **Resistive boards** run a 3-tap calibration at first boot. It maps the raw
  readings onto the panel and covers all four orientations. To repeat it,
  hold BOOT at power-on or tap Settings → Calibrate touch.
- **Capacitive boards** report panel pixels, so they start with an identity
  mapping and skip the boot calibration. If taps land in the wrong place
  (some panels mount the touch layer mirrored), run Calibrate touch once.
  The same affine fit corrects swapped or mirrored axes.

## Layout per size

The UI picks its sizes from the resolution:

| Resolution | Fonts (body / call sign) | Notes |
|---|---|---|
| 240×320 / 320×240 (2.4", 2.8", 3.2") | 14 / 20 px | Compact wording in portrait |
| 320×480 / 480×320 (3.5") | 16 / 24 px | |
| 480×480 (4.0") | 20 / 28 px | Square: portrait and landscape are the same |

The simulator renders every size: see `docs/development.md`.

## Not covered

- **Other sizes in the Sunton range:** the 1.28" and 2.1" round boards, the 1.9" and 2.2" bar boards, and the 4.3" / 5" / 7" ESP32-S3 RGB boards. Adding one means adding a new profile (see below).
- **ESP32-S3 "CYD-like" 3.5" boards** such as the JC3248W535 (QSPI AXS15231B). They aren't Sunton 3248S035 boards and need a different panel driver.

## Sources

- rzeldent, [platformio-espressif32-sunton](https://github.com/rzeldent/platformio-espressif32-sunton): per-board JSON definitions (pins, controllers, colour order).
- LovyanGFX 1.3.1: the Sunton 2432S028 autodetect (ILI9341 `offset_rotation = 2`, touch pins) and the `Panel_ST7701_guition_esp32_4848S040` init table.
- witnessmenow, [ESP32-Cheap-Yellow-Display](https://github.com/witnessmenow/ESP32-Cheap-Yellow-Display): the 2.8" pinout and the 2-USB variant notes.

## Adding a board

1. Add a `BOARD_<NAME>` block to `src/board_profiles.h`: panel, touch, native size, backlight pin and any pin differences.
2. Add an `[env:<name>]` to `platformio.ini` and the CI matrix.
3. If the board needs a new panel or bus type, add a case in `src/board_sunton.cpp`. Nothing in `lib/` changes.
