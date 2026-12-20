#!/usr/bin/env python3
"""The tests of tests/logo.sh: give convert-logo all kinds of images, and check the BMP the way that EDK2 reads it."""
import io
import struct
import subprocess
import sys

from PIL import Image

failed = False


def check(name, good, text=""):
    global failed
    print(f"{'OK   ' if good else 'FAIL '} {name}")
    if not good:
        failed = True
        print(f"      {text}")


def file(image, kind="PNG", **options):
    data = io.BytesIO()
    image.save(data, kind, **options)
    return data.getvalue()


def convert(data):
    result = subprocess.run(["convert-logo"], input=data, capture_output=True, check=False)
    return result.returncode, result.stdout, result.stderr.decode()


def accepts(name, data, size, text="", pixel=None):
    """pixel: the place and colour of one pixel, with a difference of at most 8"""
    status, bmp, log = convert(data)
    if status:
        check(name, False, log)
        return
    # the rules of TranslateBmpToGopBlt in EDK2: no compression, header of 40 bytes, full palette, exact sizes
    magic, length, _, offset, header, width, height, _, bits, compression = struct.unpack("<2sIIIIiiHHI", bmp[:34])
    data_size = (width * bits + 31) // 32 * 4 * height
    valid = (magic, length, header, bits, compression) == (b"BM", len(bmp), 40, 8, 0) and offset == 54 + 1024 and length - offset == data_size
    good = valid and (width, height) == size and text in log
    if pixel:
        found = Image.open(io.BytesIO(bmp)).convert("RGB").getpixel(pixel[0])
        good = good and all(abs(a - b) <= 8 for a, b in zip(found, pixel[1]))
        log += f" pixel {found}"
    check(name, good, f"{log} {width} x {height}, {bits} bits, data at {offset}")


def refuses(name, data, text):
    status, _, log = convert(data)
    check(name, status != 0 and text in log and log.count("\n") == 1, log or "it was accepted")


RED = (200, 30, 40)
many = Image.merge("RGB", [Image.radial_gradient("L"), Image.linear_gradient("L"), Image.linear_gradient("L").rotate(90)])

accepts("a small logo keeps its size", file(Image.new("RGB", (300, 100), RED)), (300, 100), pixel=((5, 5), RED))
accepts("a logo of the largest size", file(Image.new("RGB", (600, 400), RED)), (600, 400))
accepts("a large logo of 3:2 is made smaller", file(Image.new("RGB", (3000, 2000), RED)), (600, 400), "made smaller: 3000 x 2000", ((300, 200), RED))
accepts("a shape that is 3:2 after rounding", file(Image.new("RGB", (1000, 667), RED)), (600, 400), "made smaller")
accepts("too many colours are reduced", file(many), (256, 256), "reduced to 256 colours")
accepts("JPEG", file(Image.new("RGB", (60, 40), RED), "JPEG"), (60, 40), pixel=((30, 20), RED))
accepts("JPEG for print (CMYK)", file(Image.new("CMYK", (60, 40), (0, 255, 255, 0)), "JPEG"), (60, 40), pixel=((30, 20), (255, 0, 0)))
accepts("BMP", file(Image.new("RGB", (60, 40), RED), "BMP"), (60, 40), pixel=((30, 20), RED))
accepts("16 bits of grey", file(Image.new("I;16", (60, 40), 0x8080)), (60, 40), pixel=((30, 20), (128, 128, 128)))
clear = Image.new("RGBA", (60, 40), (255, 255, 255, 0))
clear.paste((*RED, 255), (20, 10, 40, 30))
accepts("transparent becomes black", file(clear), (60, 40), pixel=((1, 1), (0, 0, 0)))

refuses("a large logo of another shape", file(Image.new("RGB", (1600, 400), RED)), "background of 1602 x 1068")
refuses("a tall logo", file(Image.new("RGB", (100, 401), RED)), "background of 603 x 402")
refuses("another type of file", file(Image.new("RGB", (60, 40), RED), "GIF"), "GIF is not supported")
refuses("a file that is not an image", b"hello", "cannot read the image")
refuses("a damaged image", file(many)[:2000], "cannot read the image")
refuses("an empty file", b"", "cannot read the image")
refuses("a black image", file(Image.new("RGB", (60, 40))), "nothing to see")
refuses("an image with too many pixels", file(Image.new("1", (12000, 8000), 1)), "much too large")
sys.exit(failed)
