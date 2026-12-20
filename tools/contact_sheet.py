#!/usr/bin/env python3
"""Tile simulator PNGs into one image per prefix: contact_sheet.py <dir> <prefix> <out.png> [cols]"""
import pathlib
import sys

from PIL import Image, ImageDraw

d, prefix, out = pathlib.Path(sys.argv[1]), sys.argv[2], sys.argv[3]
cols = int(sys.argv[4]) if len(sys.argv) > 4 else 3
files = sorted(d.glob(prefix + "*.png"))
imgs = [Image.open(f).convert("RGB") for f in files]
w = max(i.width for i in imgs)
h = max(i.height for i in imgs)
rows = (len(imgs) + cols - 1) // cols
gap, cap = 8, 16
sheet = Image.new("RGB", (cols * (w + gap) + gap, rows * (h + gap + cap) + gap), (70, 70, 70))
dr = ImageDraw.Draw(sheet)
for k, (f, im) in enumerate(zip(files, imgs)):
    x = gap + (k % cols) * (w + gap)
    y = gap + (k // cols) * (h + gap + cap)
    dr.text((x, y), f.stem.replace(prefix, ""), fill=(255, 255, 255))
    sheet.paste(im, (x, y + cap))
sheet.save(out)
print(out, sheet.size)
