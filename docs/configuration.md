# Configuration

The monitor has no web page, no app and no network management: the building's
guest Wi-Fi isolates clients, so nothing can reach the device. Everything is
set on the screen or in a file on the microSD card.

## Where settings live

1. **`/wa0rc/config.json` on the SD card** (FAT32). This is the master copy.
2. **Internal memory (NVS)**: a copy of the last good settings, used when the
   card is missing or its file can't be read.
3. **Built-in defaults** when neither exists.

Changes made on the screen are saved to both the card and internal memory:
Wi-Fi, rotation, touch calibration, and under **Settings → Display & timing**
brightness, `schedule.enabled`, the screensaver (`display.saver_*`),
`display.refresh_minutes`, `poll_seconds` and `stale_seconds`. That page
offers a fixed set of choices for each and saves when you leave it;
brightness changes as you tap. It keeps `stale_seconds` at least twice
`poll_seconds`. When a card is inserted that has no
`config.json`, the device writes its current settings there, so you can take
the card to a computer and edit them.

If the file isn't valid JSON, the device renames it to `config.bad.json`,
keeps running on the last good settings and shows a warning (⚠ in the top bar,
details under Settings). Individual bad fields are reported the same way and
keep their default value.

> **Passwords are stored in plain text** on the card and in internal memory.
> Use a card that stays with the device.

## Fields

See [`config.example.json`](../config.example.json).

| Field | Default | Meaning |
|---|---|---|
| `wifi` | `[]` | Networks in priority order. `password` empty = open network. Passwords are 8–63 characters. |
| `feed_url` | `https://wa0rc.org/api/status` | Status feed. Must be `https://`. |
| `poll_seconds` | `60` | How often to fetch (30–3600). The feed caches for 60 s, so faster is pointless. |
| `stale_seconds` | `600` | After this long without fresh data the screen shows **NO DATA** (120–86400). |
| `timezone` | `CST6CDT,M3.2.0,M11.1.0` | POSIX TZ string (US Central with DST). |
| `schedule.enabled` | `true` | `false` = backlight always on. |
| `schedule.days` | Mon–Fri | `["mon","tue",...]` |
| `schedule.on` / `off` | `07:00` / `18:00` | Local time. `off` earlier than `on` = window runs past midnight. Inside the window the screen is always lit. Outside it, the screen turns off after 15 minutes without a touch; touching it turns it back on. |
| `display.rotation` | `1` | 0–3. The ⟳ button on screen cycles it. |
| `display.brightness` | `200` | 1–255 while the screen is on. |
| `display.invert` | `false` | Flip panel colour inversion (some CYD batches show a negative image). |
| `display.bgr` | `false` | Swap red and blue (some CYD batches). |
| `display.saver_minutes` | `30` | Screensaver after this many minutes on the station screen without a touch. `0` = off, otherwise 5–240. |
| `display.saver_seconds` | `60` | How long the screensaver runs (10–600). A tap ends it early and isn't passed on to the screen. |
| `display.saver_style` | `cycle` | `bounce` (a block with the clock and every station's state, bouncing off the edges), `stars` (starfield), `mystify` (bouncing outlines), or `cycle` to take turns. |
| `display.refresh_minutes` | `15` | When the screen turns off, cycle full-screen colours for this long with the backlight off, then put the panel to sleep (0–120). `0` = sleep at once. |
| `touch` | (none) | Touch calibration written by the calibration screen. Delete it to recalibrate. |
| `stations` | 3 WA0RC stations | Display order and the mode label shown under each call sign. Stations in the feed but not listed here appear last. |

## Image retention

LCD panels keep a faint copy of an image that stays put for hours (ghosting).
It fades, but the station screen hardly changes, so the monitor works against it:

- **Pixel drift:** the station screen moves by one pixel every 2 minutes,
  through every offset up to 2 pixels in each direction (about 1.5 hours for a
  full round). Nobody notices a one-pixel move; edges don't stay on the same
  pixels.
- **Screensaver** (`display.saver_*`): after 30 quiet minutes, a minute of
  animation, then the station screen again. The `bounce` style still shows
  each station's state. Open setup screens hold it off. **Settings → Preview
  screensaver** shows it now (the next style in turn with `cycle`); tap to
  close.
- **In the dark:** turning the backlight off alone doesn't help, because the
  panel keeps driving the same image. So when the screen turns off, it first
  cycles full-screen colours with the backlight off (`display.refresh_minutes`),
  then puts the panel to sleep so it drives nothing. A touch wakes it: the
  backlight comes on once the current screen has been redrawn.

With `schedule.enabled` set to `false` the screen never turns off, so only the
drift and the screensaver run.

## SD card

- **Filesystem:** FAT32 (or FAT16). Cards over 32 GB usually ship as **exFAT**, which these boards can't read. The card is then ignored and settings live only in internal memory.
- **Format on the device:** Settings → SD card shows the card type, size, filesystem, space used, and whether `config.json` is present.
  - **Format SD card** opens a warning dialog with the card size and how many files will be lost.
  - To erase, press and **hold the red button for 3 seconds**; letting go early resets the hold. Cancel, tapping outside the dialog, 30 s without a touch, or the screen turning off all cancel it.
  - Before erasing, the current settings are saved to internal memory. Afterwards they're written back to the card and read back to check them.
  - Cards up to 2 GB are formatted as FAT16, larger ones as FAT32, as one partition. Everything else on the card is lost.
- **Firmware update waiting:** if `/wa0rc/firmware.bin` is on the card, formatting is refused until the update has been installed (restart) or the file has been removed.
- **No write-protect check:** microSD cards have no write-protect switch the board can read. A locked full-size adapter shows up as a format error.

## Extra trusted certificates

The firmware trusts the root CAs Cloudflare uses for wa0rc.org (Google Trust
Services, Let's Encrypt, SSL.com, Sectigo/USERTrust). If the feed ever moves to
a CA outside that list, put the root certificate(s) in PEM form at
`/wa0rc/ca.pem`; no firmware update is needed.

## Clock

The clock comes from NTP. Guest networks often block NTP, so if it hasn't
synced 15 s after Wi-Fi connects, the device reads the `Date` header from
`http://wa0rc.org/` instead (needed to check that HTTPS certificates haven't expired).
