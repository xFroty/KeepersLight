"""Makes the block of 3D noise that the fire and smoke shaders are shaped from.

    python Tools/make_noise.py

Writes Tools/blender/sources/vfx_noise.png: a cube of 64 points a side, laid out as 8 x 8 slices.
It repeats seamlessly in all three directions. Needs numpy and Pillow.

    R, G, B  three independent clouds (Perlin noise), which also push each other about
    A        round lumps (inverted cell noise), for the cauliflower look of smoke
"""
import os

import numpy as np
from PIL import Image

SIDE = 64
TILES = 8
HERE = os.path.dirname(os.path.abspath(__file__))


def grid():
    axis = (np.arange(SIDE) + 0.5) / SIDE
    return np.stack(np.meshgrid(axis, axis, axis, indexing="ij"), axis=-1)  # z, y, x


def perlin(points, cells, random):
    """Gradient noise that repeats every `cells` cells across the cube."""
    slope = random.normal(size=(cells, cells, cells, 3))
    slope /= np.linalg.norm(slope, axis=-1, keepdims=True)
    scaled = points * cells
    low = np.floor(scaled).astype(int)
    part = scaled - low
    ease = part * part * part * (part * (part * 6 - 15) + 10)
    total = np.zeros(points.shape[:-1])
    for corner in np.ndindex(2, 2, 2):
        corner = np.array(corner)
        at = (low + corner) % cells
        value = np.sum(slope[at[..., 0], at[..., 1], at[..., 2]] * (part - corner), axis=-1)
        weight = np.prod(np.where(corner, ease, 1 - ease), axis=-1)
        total += value * weight
    return total


def lumps(points, cells, random):
    """One minus the distance to the nearest of one scattered point per cell."""
    seeds = random.uniform(size=(cells, cells, cells, 3))
    scaled = points * cells
    low = np.floor(scaled).astype(int)
    nearest = np.full(points.shape[:-1], 9.0)
    for step in np.ndindex(3, 3, 3):
        cell = low + np.array(step) - 1
        wrapped = cell % cells
        seed = cell + seeds[wrapped[..., 0], wrapped[..., 1], wrapped[..., 2]]
        nearest = np.minimum(nearest, np.linalg.norm(scaled - seed, axis=-1))
    return np.clip(1.0 - nearest, 0.0, 1.0)


def spread(values):
    """Stretches to the full 0..1 range, ignoring the rarest extremes."""
    low, high = np.percentile(values, (0.2, 99.8))
    return np.clip((values - low) / (high - low), 0.0, 1.0)


def main():
    random = np.random.default_rng(1883)
    points = grid()
    channels = []
    for _ in range(3):
        channels.append(spread(sum(perlin(points, cells, random) * weight
                                   for cells, weight in ((4, 1.0), (8, 0.5), (16, 0.25)))))
    channels.append(spread(sum(lumps(points, cells, random) * weight
                               for cells, weight in ((4, 0.625), (8, 0.25), (16, 0.125)))))
    cube = np.stack(channels, axis=-1)  # z, y, x, channel
    sheet = np.zeros((SIDE * TILES, SIDE * TILES, 4), dtype=np.uint8)
    for z in range(SIDE):
        top, left = (z // TILES) * SIDE, (z % TILES) * SIDE
        sheet[top:top + SIDE, left:left + SIDE] = np.round(cube[z] * 255).astype(np.uint8)
    path = os.path.join(HERE, "blender", "sources", "vfx_noise.png")
    Image.fromarray(sheet).save(path, optimize=True)
    print("wrote", path, "means", [round(float(c.mean()), 3) for c in channels])


if __name__ == "__main__":
    main()
