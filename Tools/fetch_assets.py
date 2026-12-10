"""Downloads the CC0 models and textures the island uses from Poly Haven.

    python Tools/fetch_assets.py <empty cache folder> [--sizes]

The list below is the single source for what is imported and credited.
"""
import hashlib
import json
import os
import sys
import urllib.request

AGENT = {"User-Agent": "asset-fetch/1.0"}
API = "https://api.polyhaven.com/files/"

# asset id -> texture resolution
MODELS = {
    # shore and cliffs
    "coastal_cliff_01": "2k",
    "coastal_cliff_02": "2k",
    "coast_rocks_01": "2k",
    "coast_rocks_05": "2k",
    "coast_land_rocks_02": "1k",
    "boulder_01": "2k",
    "rock_09": "1k",
    "rock_07": "1k",
    "rock_moss_set_01": "1k",
    # plants and dead wood
    "grass_medium_01": "1k",
    "grass_medium_02": "1k",
    "dead_tree_trunk": "1k",
    "dead_tree_trunk_02": "1k",
    "dry_branches_medium_01": "1k",
    "tree_stump_01": "1k",
    # gameplay objects
    "portable_generator": "2k",
    "barrel_stove": "1k",
    "metal_jerrycan": "1k",
    "metal_toolbox": "1k",
    # set dressing
    "Barrel_01": "1k",
    "barrel_03": "1k",
    "wooden_crate_01": "1k",
    "wooden_crate_02": "1k",
    "lifebuoy": "1k",
    "Lantern_01": "1k",
    "old_tyre": "1k",
    "ocean_buoy": "1k",
    "modular_wooden_pier": "1k",
    "small_plastic_torch": "1k",
    "vintage_radio_transceiver": "1k",
}

TEXTURES = {
    "rocky_terrain_02": "2k",
    "coast_sand_rocks_02": "2k",
    "mossy_rock": "2k",
    "white_plaster_rough_02": "2k",
    "rustic_stone_wall_02": "2k",
    "rusty_painted_metal": "1k",
    "weathered_planks": "1k",
}

TEXTURE_MAPS = ("Diffuse", "nor_dx", "Rough")


def get_json(url):
    with urllib.request.urlopen(urllib.request.Request(url, headers=AGENT), timeout=120) as response:
        return json.load(response)


def download(url, path, md5):
    if os.path.exists(path) and hashlib.md5(open(path, "rb").read()).hexdigest() == md5:
        return
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with urllib.request.urlopen(urllib.request.Request(url, headers=AGENT), timeout=300) as response:
        data = response.read()
    if hashlib.md5(data).hexdigest() != md5:
        raise RuntimeError("Checksum mismatch for " + url)
    with open(path, "wb") as handle:
        handle.write(data)


def safe_join(root, relative):
    path = os.path.normpath(os.path.join(root, relative))
    if not path.startswith(os.path.normpath(root) + os.sep):
        raise RuntimeError("Refusing path outside the cache: " + relative)
    return path


def files_of(asset, size, is_model):
    listing = get_json(API + asset)
    if is_model:
        entry = listing["gltf"][size]["gltf"]
        yield asset + ".gltf", entry
        yield from entry["include"].items()
    else:
        for name in TEXTURE_MAPS:
            entry = listing[name][size]["jpg"]
            yield "%s_%s.jpg" % (asset, name), entry


def main():
    cache = os.path.abspath(sys.argv[1])
    only_sizes = "--sizes" in sys.argv
    total = 0
    for group, is_model in ((MODELS, True), (TEXTURES, False)):
        kind = "models" if is_model else "textures"
        for asset, size in group.items():
            root = os.path.join(cache, kind, asset)
            bytes_here = 0
            for relative, entry in files_of(asset, size, is_model):
                bytes_here += entry["size"]
                if not only_sizes:
                    download(entry["url"], safe_join(root, relative), entry["md5"])
            total += bytes_here
            print("%-8s %-24s %s %6.1f MB" % (kind[:-1], asset, size, bytes_here / 1e6))
    print("total %.0f MB" % (total / 1e6))


if __name__ == "__main__":
    main()
