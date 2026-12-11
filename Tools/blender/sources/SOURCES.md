# Where the files in this folder come from

The `vfx_*.png` files are this project's own work: `vfx_fire.png` and `vfx_explosion.png` are
made by `Tools/blender/build_vfx.py` and `vfx_noise.png` by `Tools/make_noise.py`. The rest
are cut down from two downloads.

Both originals are CC0 (public domain dedication). They were cut down to what the
build needs by `Tools/blender/prepare_sources.py`; the originals are not kept here.

## hand_realistic.npz

The keeper's gloves are posed from this hand.

- Asset: "Hand - Realistic" from Blender Studio's Human Base Meshes bundle v1.2.0
- Author: Dan Ulrich (from the asset's own metadata)
- Licence: CC0
- Download: https://download.blender.org/demo/asset-bundles/human-base-meshes/human-base-meshes-bundle-v1.2.0.zip
- SHA-256 of the zip: `b7421350cbad8425dd1ba93c4248867a1c236cc8a3a3dc140d4c2a03144c4bad`
- SHA-256 of `human_base_meshes_bundle.blend`: `6ce3e6523c08d8756f211c134d6aaae244cccf6d4c235b75df3f881b31ad946b`
- Kept: vertex positions (cm), faces and sculpt face sets at the highest subdivision level

## flare_gun.fbx and flare_gun_*

- Asset: the flare gun in "Free CC0 Guns & Explosives Pack"
- Author: 3dmodelscc0
- Licence: CC0 (stated on the page)
- Page: https://3dmodelscc0.itch.io/free-cc0-guns-explosives-pack
  (a name-your-own-price download; no account or payment needed)
- SHA-256 of the pack (RAR): `275679f1f8c7d22aa413c04012571a92e6c7b266ed7174125b64b9d8533f7a1a`
- SHA-256 of `FlareGun.fbx`: `1532688fdeed461f457015517205633e71ad9da124584d6fd822c7c01049f3c0`
- Kept: the FBX as it is; the maps scaled to 1024 px, with roughness (green) and
  metal (blue) packed into one

## Not here

The torch is Poly Haven's `small_plastic_torch` (CC0, by Abiyyu Panggalih,
https://polyhaven.com/a/small_plastic_torch). `Tools/fetch_assets.py` downloads it
with the other scans, and `build_props.py` reads it from there.

## Remaking these files

```
blender --background --factory-startup --disable-autoexec --python-exit-code 1 \
    --python Tools/blender/prepare_sources.py -- <human_base_meshes_bundle.blend> <Flare_Gun folder>
```
