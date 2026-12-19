#!/usr/bin/env python3
"""Convert an image into the boot logo of UEFI: logo.py <image> <Logo.bmp>

UEFI shows a BMP with at most 256 colours, in the middle of a black screen. A larger image is made smaller, so that it fits on
the smallest screen (640 x 480) with the text below it.
"""
import sys

from PIL import Image

MAX_SIZE = (600, 400)

try:
    image = Image.open(sys.argv[1])
    if image.format not in ("PNG", "JPEG", "BMP"):
        sys.exit(f"LOGO: {image.format} is not supported, use PNG, JPEG or BMP")
    image = image.convert("RGBA")
except OSError as error:
    sys.exit(f"LOGO: cannot read the image: {error}")
image.thumbnail(MAX_SIZE, Image.Resampling.LANCZOS)
logo = Image.new("RGB", image.size, "black")
logo.paste(image, mask=image.getchannel("A"))
logo.quantize(256).save(sys.argv[2], "BMP")
print(f"logo: {logo.width} x {logo.height}")
