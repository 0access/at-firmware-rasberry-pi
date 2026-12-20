#!/usr/bin/env python3
"""Check the custom boot logo, and convert it for UEFI: logo.py < image > Logo.bmp

UEFI shows a BMP in the middle of a black screen. 600 x 400 fits on the smallest screen (640 x 480) with the text below it, and
256 colours keep it small enough for the firmware. A larger image is made smaller when it has the same shape (3:2), and more
colours are reduced to 256. Everything that cannot be converted stops the build, with the reason.
"""
import io
import sys
import warnings

from PIL import Image, ImageOps

WIDTH, HEIGHT = 600, 400
COLOURS = 256


def stop(reason):
    sys.exit(f"ERROR CUSTOM_BOOT_LOGO: {reason}")


def tell(text):
    print(f"OK    CUSTOM_BOOT_LOGO: {text}", file=sys.stderr)


def read(data):
    """The image on a black background"""
    warnings.simplefilter("error", Image.DecompressionBombWarning)
    try:
        with Image.open(io.BytesIO(data)) as image:
            if image.format not in ("PNG", "JPEG", "BMP"):
                stop(f"{image.format} is not supported, use PNG, JPEG or BMP")
            image = ImageOps.exif_transpose(image)   # a photo can be stored on its side
            if image.mode.startswith("I"):           # 16 bits of grey
                image = image.convert("I").point(lambda value: value * (1 / 257)).convert("L")
            if image.mode == "CMYK":
                image = image.convert("RGB")
            image = image.convert("RGBA")
    except (Image.DecompressionBombWarning, Image.DecompressionBombError):
        stop(f"the image is much too large, make it {WIDTH} x {HEIGHT} pixels")
    except Exception as error:   # a damaged file can give any exception
        stop(f"cannot read the image, is it damaged? ({error})")
    logo = Image.new("RGB", image.size, "black")
    logo.paste(image, mask=image.getchannel("A"))
    return logo


def resize(logo):
    width, height = logo.size
    if width <= WIDTH and height <= HEIGHT:
        return logo
    if abs(width * HEIGHT - height * WIDTH) > 0.01 * width * HEIGHT:
        # the smallest 3:2 canvas around the image
        unit = max(-(-width // 3), -(-height // 2))
        stop(f"the image is {width} x {height} pixels. That is larger than {WIDTH} x {HEIGHT}, and it cannot be made smaller because its shape "
             f"is not 3:2. Crop it, or put it on a background of {unit * 3} x {unit * 2}")
    tell(f"made smaller: {width} x {height} to {WIDTH} x {HEIGHT}")
    return logo.resize((WIDTH, HEIGHT), Image.Resampling.LANCZOS)


def reduce(logo):
    if logo.getcolors(COLOURS) is None:
        tell(f"reduced to {COLOURS} colours")
    logo = logo.quantize(COLOURS)
    # always a full palette: EDK2 wants one
    palette = logo.getpalette()
    logo.putpalette(palette + [0] * (3 * COLOURS - len(palette)))
    return logo


picture = resize(read(sys.stdin.buffer.read()))
if not picture.getbbox():
    stop("there is nothing to see: the image is empty or black, and the background is black")
result = io.BytesIO()
reduce(picture).save(result, "BMP")
sys.stdout.buffer.write(result.getvalue())
tell(f"{picture.width} x {picture.height} pixels")
