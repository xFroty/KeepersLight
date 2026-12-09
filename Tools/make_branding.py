"""Makes the game's icon and start-up splash from a shot of the game.

    python Tools/make_branding.py

Reads docs/screenshots/poster.jpg (the tour's 00_poster) and writes
Build/Windows/Application.ico, Content/Splash/Splash.png and the README's
docs/screenshots/banner.jpg. Needs Pillow.
"""
import os

from PIL import Image, ImageDraw, ImageFilter, ImageFont

PROJECT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FONT = os.path.join(PROJECT, "Content", "KeepersLight", "Fonts", "Cinzel.ttf")
POSTER = os.path.join(PROJECT, "docs", "screenshots", "poster.jpg")

AMBER = (255, 190, 90)
IVORY = (232, 226, 208)
# Where the tower stands in the poster, as shares of its width and height.
TOWER_X = 0.678
TOWER_MIDDLE = 0.43


def poster(gamma):
    """The shot with its shadows lifted, so it still reads when it is small."""
    image = Image.open(POSTER).convert("RGB")
    return image.point([round(255 * (v / 255.0) ** gamma) for v in range(256)] * 3)


def icon():
    image = poster(0.72)
    side = int(image.height * 0.66)
    left = int(image.width * TOWER_X - side / 2)
    top = int(image.height * TOWER_MIDDLE - side / 2)
    image = image.crop((left, top, left + side, top + side)).resize((512, 512), Image.LANCZOS)
    path = os.path.join(PROJECT, "Build", "Windows", "Application.ico")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    image.save(path, sizes=[(s, s) for s in (16, 24, 32, 48, 64, 128, 256)])


def splash():
    width, height = 960, 540
    image = poster(0.85).resize((width, height), Image.LANCZOS)
    # A little more night behind the title.
    shade = Image.new("L", (width, height), 0)
    ImageDraw.Draw(shade).rectangle([-100, 90, int(width * 0.46), 380], fill=120)
    image.paste(Image.new("RGB", image.size, (4, 6, 10)), (0, 0), shade.filter(ImageFilter.GaussianBlur(70)))
    draw = ImageDraw.Draw(image)
    draw.text((64, 150), "KEEPER'S", font=ImageFont.truetype(FONT, 62), fill=IVORY)
    draw.text((60, 212), "LIGHT", font=ImageFont.truetype(FONT, 108), fill=AMBER)
    path = os.path.join(PROJECT, "Content", "Splash", "Splash.png")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    image.save(path)
    # The same picture heads the README.
    image.save(os.path.join(PROJECT, "docs", "screenshots", "banner.jpg"), quality=88, optimize=True, progressive=True)


icon()
splash()
print("branding written")
