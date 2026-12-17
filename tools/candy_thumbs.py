"""Crops an engine icon render (a candy on black) to a square around the candy, 256 px.
Usage: py candy_thumbs.py <render.png> <thumb.png>   (called by tools/candy_thumbs.ps1)"""
import sys

import numpy as np
from PIL import Image

SIZE = 256
MARGIN = 0.14  # of the candy's larger side, on each side

src, dst = sys.argv[1], sys.argv[2]
img = Image.open(src).convert("RGB")
a = np.asarray(img).astype(np.int32)
mask = a.max(axis=2) > 10
ys, xs = np.nonzero(mask)
if len(xs) == 0:
    raise SystemExit(f"{src}: nothing on the background")
x0, x1, y0, y1 = xs.min(), xs.max() + 1, ys.min(), ys.max() + 1
side = max(x1 - x0, y1 - y0) * (1 + 2 * MARGIN)
cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
box = (int(cx - side / 2), int(cy - side / 2), int(cx + side / 2), int(cy + side / 2))
canvas = Image.new("RGB", (box[2] - box[0], box[3] - box[1]))
canvas.paste(img.crop((max(box[0], 0), max(box[1], 0), min(box[2], img.width), min(box[3], img.height))),
             (max(-box[0], 0), max(-box[1], 0)))
canvas.resize((SIZE, SIZE), Image.LANCZOS).save(dst, optimize=True)
