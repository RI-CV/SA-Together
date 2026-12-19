#!/usr/bin/env python3
"""
Draws the launcher's logo, src/launcher/res/images/logo.png: the name in the game's gothic face, white with its black edge and
a soft shadow (python tools/launcher_logo.py; needs Pillow).
"""
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter, ImageFont

RES = Path(__file__).resolve().parent.parent / "src" / "launcher" / "res"
NAME, WIDTH, SCALE = "SA Together", 1320, 2  # three times its size on the 1280x720 canvas, drawn twice as big

font = ImageFont.truetype(str(RES / "fonts" / "sa-gothic.ttf"), 300 * SCALE)
edge, pad = 11 * SCALE, 40 * SCALE
box = font.getbbox(NAME, stroke_width=edge)
size = (box[2] - box[0] + 2 * pad, box[3] - box[1] + 2 * pad)
at = (pad - box[0], pad - box[1])
shadow = Image.new("L", size, 0)
ImageDraw.Draw(shadow).text((at[0] + 8 * SCALE, at[1] + 10 * SCALE), NAME, 200, font, stroke_width=edge, stroke_fill=200)
logo = Image.new("RGBA", size, (0, 0, 0, 0))
logo.putalpha(shadow.filter(ImageFilter.GaussianBlur(7 * SCALE)))
letters = Image.new("RGBA", size, (0, 0, 0, 0))
ImageDraw.Draw(letters).text(at, NAME, (255, 255, 255, 255), font, stroke_width=edge, stroke_fill=(0, 0, 0, 255))
logo = Image.alpha_composite(logo, letters)
logo = logo.crop(logo.getbbox())
logo = logo.resize((WIDTH, round(WIDTH * logo.height / logo.width)), Image.LANCZOS)
logo.save(RES / "images" / "logo.png", optimize=True)
print(logo.size)
