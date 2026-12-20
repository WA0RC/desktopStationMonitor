#!/usr/bin/env python3
"""Smoke test on a real board over USB (CI has no hardware).

Restarts the board, reads its serial log and checks that it boots, doesn't
crash, and fetches the station feed. Wi-Fi must already be set up.

  pio run -e cyd2usb -t upload && python3 tools/hw_smoke.py [--port /dev/ttyUSB0]

Needs pyserial (PlatformIO's own Python has it). Exit code 0 = pass.
"""
import argparse
import re
import sys
import time

BAD = [
    (r"Guru Meditation|Backtrace:|abort\(\) was called|assert failed|stack overflow", "crash"),
    (r"reset reason: (CRASH|BROWNOUT)", "reset after a crash or power dip"),
    (r"feed failed", "feed fetch failed"),
    (r"SD card write failed|SD remount failed|SD: lost|can't open /wa0rc", "SD card write failed"),
]


def check(lines, want_fetches):
    """Returns (problems, boots, good fetches) for an iterable of log lines."""
    problems, boots, fetches = [], 0, 0
    for line in lines:
        if "WA0RC desk monitor" in line:
            boots += 1
            if boots > 1:
                problems.append("restarted by itself")
        if "feed ok" in line:
            fetches += 1
        problems += [f"{why}: {line.strip()}" for pat, why in BAD if re.search(pat, line)]
        if problems or fetches >= want_fetches:
            break
    return problems, boots, fetches


def read_board(port, seconds):
    import serial

    with serial.Serial(port, 115200, timeout=0.5) as s:
        s.dtr = False  # BOOT released
        s.rts = True  # EN low: hold in reset
        time.sleep(0.2)
        s.reset_input_buffer()
        s.rts = False
        end = time.time() + seconds
        while time.time() < end:
            line = s.readline().decode("utf-8", "replace")
            if line:
                print(line.rstrip())
                yield line


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--port", default="/dev/ttyUSB0")
    ap.add_argument("--seconds", type=float, default=None, help="give up after this long (default: 75 per fetch)")
    ap.add_argument("--fetches", type=int, default=2, help="good fetches needed to pass")
    a = ap.parse_args()
    a.seconds = a.seconds or 75 * a.fetches
    problems, boots, fetches = check(read_board(a.port, a.seconds), a.fetches)
    if not boots:
        problems.append("no boot message (wrong port, or not this firmware?)")
    if fetches < a.fetches and not problems:
        problems.append(f"only {fetches} of {a.fetches} fetches in {a.seconds:.0f} s (is Wi-Fi set up?)")
    print("\nFAIL\n  " + "\n  ".join(problems) if problems else f"\nPASS: booted, {fetches} good fetches")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
