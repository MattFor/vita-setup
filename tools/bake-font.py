#!/usr/bin/env python3
"""Draw the letters of the app into assets/font.bin.

bake-font.py MEDIUM.ttf SEMIBOLD.ttf OUT

For each font of `enum font` in src/draw.h: the line height, then for each letter from space to ~ its width, height,
left, top (one byte each) and its advance in 1/64 pixel (two bytes), then the coverage of all letters, one byte a pixel.
"""

import struct
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

FONTS = [(18, 0), (22, 0), (24, 1), (34, 1)]


def bake(path: str, size: int) -> bytes:
	font = ImageFont.truetype(path, size, layout_engine=ImageFont.Layout.BASIC)
	ascent, descent = font.getmetrics()
	table, pixels = b"", b""
	for code in range(32, 127):
		letter = chr(code)
		left, top, right, bottom = font.getbbox(letter)
		width, height = max(right - left, 0), max(bottom - top, 0)
		image = Image.new("L", (width or 1, height or 1))
		ImageDraw.Draw(image).text((-left, -top), letter, fill=255, font=font)
		table += struct.pack("<BBbbH", width, height, left, top, round(font.getlength(letter) * 64))
		pixels += image.tobytes() if width and height else b""
	return struct.pack("<HI", ascent + descent, len(pixels)) + table + pixels


if __name__ == "__main__":
	if len(sys.argv) != 4:
		sys.exit(__doc__)
	Path(sys.argv[3]).write_bytes(b"".join(bake(sys.argv[1 + weight], size) for size, weight in FONTS))
