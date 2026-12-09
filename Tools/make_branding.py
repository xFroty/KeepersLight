"""Draws the game's icon and start-up splash.

    python Tools/make_branding.py

Writes Build/Windows/Application.ico and Content/Splash/Splash.png. Needs Pillow.
"""
import math
import os
import random

from PIL import Image, ImageDraw, ImageFilter, ImageFont

PROJECT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FONT = os.path.join(PROJECT, "Content", "KeepersLight", "Fonts", "Cinzel.ttf")

SKY_TOP = (6, 10, 20)
SKY_LOW = (30, 44, 66)
SEA = (3, 6, 11)
AMBER = (255, 190, 90)
IVORY = (232, 226, 208)


def night(width, height, horizon):
    image = Image.new("RGB", (width, height))
    draw = ImageDraw.Draw(image)
    for y in range(height):
        t = min(1.0, y / (height * horizon))
        draw.line([(0, y), (width, y)], fill=tuple(int(a + (b - a) * t * t) for a, b in zip(SKY_TOP, SKY_LOW)))
    sea_top = int(height * horizon)
    draw.rectangle([0, sea_top, width, height], fill=SEA)
    rng = random.Random(4)
    for _ in range(width // 3):
        y = rng.randint(sea_top + 2, height - 1)
        x = rng.randint(0, width)
        draw.line([(x, y), (x + rng.randint(3, 18), y)], fill=(18, 28, 44))
    return image


def beam(image, origin, angle, spread, length, strength):
    layer = Image.new("L", image.size, 0)
    draw = ImageDraw.Draw(layer)
    points = [origin]
    for offset in (-spread, spread):
        a = math.radians(angle + offset)
        points.append((origin[0] + math.cos(a) * length, origin[1] + math.sin(a) * length))
    draw.polygon(points, fill=strength)
    layer = layer.filter(ImageFilter.GaussianBlur(max(2, image.width // 140)))
    image.paste(Image.new("RGB", image.size, AMBER), (0, 0), layer)


def tower(image, x, base, tall):
    """The lighthouse: tapered white shaft with a red band, gallery, lamp and roof."""
    draw = ImageDraw.Draw(image)
    wide, narrow = tall * 0.17, tall * 0.11
    top = base - tall * 0.78

    def edge(t):
        return wide + (narrow - wide) * t

    def band(low, high, color):
        y0, y1 = base + (top - base) * low, base + (top - base) * high
        draw.polygon([(x - edge(low), y0), (x + edge(low), y0), (x + edge(high), y1), (x - edge(high), y1)], fill=color)

    band(0.0, 0.4, (150, 150, 146))
    band(0.4, 0.62, (120, 34, 26))
    band(0.62, 1.0, (150, 150, 146))
    draw.rectangle([x - narrow * 1.45, top - tall * 0.025, x + narrow * 1.45, top], fill=(30, 30, 32))
    draw.rectangle([x - narrow * 0.85, top - tall * 0.13, x + narrow * 0.85, top - tall * 0.025], fill=(255, 224, 150))
    for k in (-0.4, 0.0, 0.4):
        draw.line([(x + narrow * k, top - tall * 0.13), (x + narrow * k, top - tall * 0.025)],
                  fill=(40, 30, 20), width=max(1, int(tall * 0.006)))
    draw.polygon([(x - narrow * 1.1, top - tall * 0.13), (x + narrow * 1.1, top - tall * 0.13),
                  (x, top - tall * 0.22)], fill=(110, 30, 22))
    rng = random.Random(11)
    rocks = [(x - tall * 0.55, base + tall * 0.07)]
    for i in range(9):
        rocks.append((x - tall * 0.45 + i * tall * 0.11, base - rng.uniform(-0.01, 0.045) * tall))
    rocks.append((x + tall * 0.55, base + tall * 0.07))
    draw.polygon(rocks, fill=(8, 10, 14))
    return (x, top - tall * 0.077)


def lamp(image, scale_x, tall, base, spread):
    probe = Image.new("RGB", image.size)
    origin = tower(probe, scale_x, base, tall)
    beam(image, origin, 188, spread, image.width * 1.4, 105)
    beam(image, origin, -8, spread, image.width * 1.4, 105)
    glow = Image.new("L", image.size, 0)
    r = tall * 0.16
    ImageDraw.Draw(glow).ellipse([origin[0] - r, origin[1] - r, origin[0] + r, origin[1] + r], fill=170)
    image.paste(Image.new("RGB", image.size, AMBER), (0, 0), glow.filter(ImageFilter.GaussianBlur(r * 0.6)))
    tower(image, scale_x, base, tall)


def icon():
    size = 512
    image = night(size, size, 0.82)
    lamp(image, size // 2, size * 0.86, int(size * 0.88), 9)
    path = os.path.join(PROJECT, "Build", "Windows", "Application.ico")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    image.save(path, sizes=[(s, s) for s in (16, 24, 32, 48, 64, 128, 256)])


def splash():
    width, height = 960, 540
    image = night(width, height, 0.78)
    lamp(image, int(width * 0.72), height * 0.8, int(height * 0.83), 5)
    draw = ImageDraw.Draw(image)
    draw.text((64, 150), "KEEPER'S", font=ImageFont.truetype(FONT, 62), fill=IVORY)
    draw.text((60, 212), "LIGHT", font=ImageFont.truetype(FONT, 108), fill=AMBER)
    path = os.path.join(PROJECT, "Content", "Splash", "Splash.png")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    image.save(path)


icon()
splash()
print("branding written")
