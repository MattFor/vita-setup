#!/usr/bin/env python3
"""Draw the icon and the pictures of the LiveArea into sce_sys/.

draw-pictures.py MEDIUM.ttf SEMIBOLD.ttf
"""

import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

OUT = Path(__file__).parent.parent / "sce_sys"
MASK, DEEP, EDGE, SILK, DIM, GOLD = (
	"#0f2a2e",
	"#0a1e21",
	"#4c868d",
	"#e8efea",
	"#9db6b4",
	"#e2b253",
)
SCALE = 4


class Board:
	"""A picture drawn four times as large, so that its edges are smooth."""

	def __init__(self, width: int, height: int, ground: str) -> None:
		self.size = width, height
		self.image = Image.new("RGB", (width * SCALE, height * SCALE), ground)
		self.draw = ImageDraw.Draw(self.image)

	def shape(self, points: list[tuple[float, float]], colour: str) -> None:
		self.draw.polygon([(x * SCALE, y * SCALE) for x, y in points], fill=colour)

	def disc(self, x: float, y: float, radius: float, colour: str) -> None:
		box = [
			(x - radius) * SCALE,
			(y - radius) * SCALE,
			(x + radius) * SCALE - 1,
			(y + radius) * SCALE - 1,
		]
		self.draw.ellipse(box, fill=colour)

	def text(self, x: float, y: float, font: str, size: int, colour: str, text: str) -> None:
		self.draw.text(
			(x * SCALE, y * SCALE),
			text,
			fill=colour,
			font=ImageFont.truetype(font, size * SCALE),
		)

	def save(self, name: str) -> None:
		# The console takes only pictures with a palette.
		small = self.image.resize(self.size, Image.Resampling.LANCZOS)
		small.quantize(256, Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE).save(OUT / name, optimize=True)


def mark(board: Board, x: float, y: float, unit: float, ground: str) -> None:
	"""Three traces that run into one pad: an arrow, down onto the board."""
	half, reach, pad = unit * 0.5, unit * 3.1, unit * 1.75
	board.shape(
		[
			(x - half, y - unit * 6.6),
			(x + half, y - unit * 6.6),
			(x + half, y),
			(x - half, y),
		],
		GOLD,
	)
	for side in (-1, 1):
		tip, slope = y - unit * 0.1, unit * 0.707
		board.shape(
			[
				(x, tip - slope),
				(x + side * reach, tip - slope - reach),
				(x + side * reach, tip + slope - reach),
				(x, tip + slope),
			],
			GOLD,
		)
	board.disc(x, y + unit * 0.9, pad, GOLD)
	board.disc(x, y + unit * 0.9, pad * 0.45, ground)


def main() -> None:
	medium, bold = sys.argv[1:3]
	icon = Board(128, 128, MASK)
	mark(icon, 64, 76, 12, MASK)
	icon.save("icon0.png")

	gate = Board(280, 158, DEEP)
	gate.shape([(250, 0), (280, 0), (280, 30)], MASK)
	mark(gate, 140, 82, 10, DEEP)
	gate.save("livearea/contents/startup.png")

	ground = Board(840, 500, MASK)
	ground.text(48, 34, bold, 46, SILK, "Vita Setup")
	ground.text(48, 92, medium, 24, DIM, "VitaCompanion and vitastream for this console")
	ground.shape([(0, 429), (840, 429), (840, 432), (0, 432)], EDGE)
	ground.shape([(0, 429), (300, 429), (300, 432), (0, 432)], GOLD)
	for number, x in enumerate((56, 300, 544, 788)):
		ground.disc(x, 430.5, 8, GOLD if number < 2 else EDGE)
		if number > 1:
			ground.disc(x, 430.5, 4, MASK)
	ground.save("livearea/contents/bg.png")


if __name__ == "__main__":
	if len(sys.argv) != 3:
		sys.exit(__doc__)
	main()
