#!/usr/bin/env python3
"""sheet.py OUT.png [--cols N] [--scale K] label=PNG ...: the pictures in a
grid, each under its label."""
import sys
from PIL import Image, ImageDraw

args = sys.argv[1:]
out = args.pop(0)
cols, scale = 3, 2
items = []
while args:
    a = args.pop(0)
    if a == '--cols':
        cols = int(args.pop(0))
    elif a == '--scale':
        scale = int(args.pop(0))
    else:
        label, path = a.split('=', 1)
        items.append((label, Image.open(path).convert('RGB')))
w = max(im.width for _, im in items) * scale
h = max(im.height for _, im in items) * scale
pad = 14
rows = (len(items) + cols - 1) // cols
sheet = Image.new('RGB', (cols * (w + 4) + 4, rows * (h + pad + 4) + 4), (40, 40, 40))
d = ImageDraw.Draw(sheet)
for i, (label, im) in enumerate(items):
    x = 4 + (i % cols) * (w + 4)
    y = 4 + (i // cols) * (h + pad + 4)
    d.text((x + 2, y), label, fill=(255, 255, 255))
    sheet.paste(im.resize((im.width * scale, im.height * scale), Image.NEAREST), (x, y + pad))
sheet.save(out)
