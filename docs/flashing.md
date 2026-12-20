# Flashing and updating

## Which build?

| Board | Build | Panel |
|---|---|---|
| ESP32-2432S028R CYD, one USB port (micro-USB or USB-C) | `cyd` | ILI9341 |
| CYD with two USB ports (micro-USB + USB-C) | `cyd2usb` | ST7789 |

If the picture looks like a photo negative, set `"invert": true` in
`config.json`; if red and blue are swapped, set `"bgr": true`. If it stays
white or blank, try the other build.

## First flash (USB)

CI attaches `factory.bin` (bootloader + partitions + app, flash at `0x0`) to
every build.

- **Browser:** open <https://espressif.github.io/esptool-js/> in Chrome or Edge,
  connect, add `factory.bin` at address `0x0`, Program.
- **esptool:** `esptool --chip esp32 write-flash 0x0 factory.bin`
- **From source:** `pio run -e cyd -t upload`

If the board doesn't enter download mode, hold **BOOT**, tap **RST**, release
BOOT.

## Updating without a computer

Copy the new `firmware.bin` (not `factory.bin`) to the card as
`/wa0rc/firmware.bin` and power-cycle the monitor. It flashes the file, renames
it to `firmware.bin.done` and restarts. A file that isn't an ESP32 app image is
renamed `firmware.bin.rejected`; a failed write leaves `firmware.bin.failed`
and the old firmware keeps running.

## First boot

1. **Touch calibration:** tap the centre of three red crosses. Hold **BOOT**
   while powering on to calibrate again later (or remove `touch` from
   `config.json`).
2. **Wi-Fi setup:** pick the network; for a secured network type the password
   on the on-screen keyboard. The connection is tested before it is saved.
3. The station screen appears and updates every minute.

## Serial log

`pio device monitor` (115200 baud) shows config errors, Wi-Fi and feed results.
