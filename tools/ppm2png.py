#!/usr/bin/env python3
"""Convert the simulator's PPM screenshots to PNG (needs Pillow). Usage: ppm2png.py <dir>"""
import pathlib
import sys

from PIL import Image

d = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else ".")
for ppm in sorted(d.glob("*.ppm")):
    png = ppm.with_suffix(".png")
    Image.open(ppm).save(png)
    ppm.unlink()
    print(png)
