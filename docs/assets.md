# Third-party assets

Each asset used by the game gets a row here before it is added.

Models and textures below are from [Poly Haven](https://polyhaven.com) and released under [CC0](https://creativecommons.org/publicdomain/zero/1.0/). `Tools/fetch_assets.py` downloads exactly this list.

| Asset | Kind | Source | License | Included in repository |
|---|---|---|---|---|
| coastal_cliff_01 | Model | https://polyhaven.com/a/coastal_cliff_01 | CC0 | Yes |
| coastal_cliff_02 | Model | https://polyhaven.com/a/coastal_cliff_02 | CC0 | Yes |
| coast_rocks_01 | Model | https://polyhaven.com/a/coast_rocks_01 | CC0 | Yes |
| coast_rocks_05 | Model | https://polyhaven.com/a/coast_rocks_05 | CC0 | Yes |
| coast_land_rocks_02 | Model | https://polyhaven.com/a/coast_land_rocks_02 | CC0 | Yes |
| boulder_01 | Model | https://polyhaven.com/a/boulder_01 | CC0 | Yes |
| rock_09 | Model | https://polyhaven.com/a/rock_09 | CC0 | Yes |
| rock_07 | Model | https://polyhaven.com/a/rock_07 | CC0 | Yes |
| rock_moss_set_01 | Model | https://polyhaven.com/a/rock_moss_set_01 | CC0 | Yes |
| grass_medium_01 | Model | https://polyhaven.com/a/grass_medium_01 | CC0 | Yes |
| grass_medium_02 | Model | https://polyhaven.com/a/grass_medium_02 | CC0 | Yes |
| dead_tree_trunk | Model | https://polyhaven.com/a/dead_tree_trunk | CC0 | Yes |
| dead_tree_trunk_02 | Model | https://polyhaven.com/a/dead_tree_trunk_02 | CC0 | Yes |
| dry_branches_medium_01 | Model | https://polyhaven.com/a/dry_branches_medium_01 | CC0 | Yes |
| tree_stump_01 | Model | https://polyhaven.com/a/tree_stump_01 | CC0 | Yes |
| portable_generator | Model | https://polyhaven.com/a/portable_generator | CC0 | Yes |
| barrel_stove | Model | https://polyhaven.com/a/barrel_stove | CC0 | Yes |
| metal_jerrycan | Model | https://polyhaven.com/a/metal_jerrycan | CC0 | Yes |
| metal_toolbox | Model | https://polyhaven.com/a/metal_toolbox | CC0 | Yes |
| Barrel_01 | Model | https://polyhaven.com/a/Barrel_01 | CC0 | Yes |
| barrel_03 | Model | https://polyhaven.com/a/barrel_03 | CC0 | Yes |
| wooden_crate_01 | Model | https://polyhaven.com/a/wooden_crate_01 | CC0 | Yes |
| wooden_crate_02 | Model | https://polyhaven.com/a/wooden_crate_02 | CC0 | Yes |
| lifebuoy | Model | https://polyhaven.com/a/lifebuoy | CC0 | Yes |
| Lantern_01 | Model | https://polyhaven.com/a/Lantern_01 | CC0 | Yes |
| old_tyre | Model | https://polyhaven.com/a/old_tyre | CC0 | Yes |
| ocean_buoy | Model | https://polyhaven.com/a/ocean_buoy | CC0 | Yes |
| modular_wooden_pier | Model | https://polyhaven.com/a/modular_wooden_pier | CC0 | Yes |
| small_plastic_torch | Model | https://polyhaven.com/a/small_plastic_torch | CC0 | Yes |
| vintage_radio_transceiver | Model | https://polyhaven.com/a/vintage_radio_transceiver | CC0 | Yes |
| rocky_terrain_02 | Texture | https://polyhaven.com/a/rocky_terrain_02 | CC0 | Yes |
| coast_sand_rocks_02 | Texture | https://polyhaven.com/a/coast_sand_rocks_02 | CC0 | Yes |
| mossy_rock | Texture | https://polyhaven.com/a/mossy_rock | CC0 | Yes |
| white_plaster_rough_02 | Texture | https://polyhaven.com/a/white_plaster_rough_02 | CC0 | Yes |
| rustic_stone_wall_02 | Texture | https://polyhaven.com/a/rustic_stone_wall_02 | CC0 | Yes |
| rusty_painted_metal | Texture | https://polyhaven.com/a/rusty_painted_metal | CC0 | Yes |
| weathered_planks | Texture | https://polyhaven.com/a/weathered_planks | CC0 | Yes |

## Other models

Both are [CC0](https://creativecommons.org/publicdomain/zero/1.0/). Cut-down copies sit in `Tools/blender/sources/`, with checksums in [SOURCES.md](../Tools/blender/sources/SOURCES.md).

| Asset | Author | Source | License | Included in repository |
|---|---|---|---|---|
| "Hand - Realistic", Human Base Meshes v1.2.0 | Dan Ulrich | https://download.blender.org/demo/asset-bundles/human-base-meshes/human-base-meshes-bundle-v1.2.0.zip | CC0 | Yes, posed and dressed as the keeper's gloves |
| Flare gun, Free CC0 Guns & Explosives Pack | 3dmodelscc0 | https://3dmodelscc0.itch.io/free-cc0-guns-explosives-pack | CC0 | Yes |

## Fonts

Both are under the [SIL Open Font License 1.1](https://openfontlicense.org); the license texts sit beside the files in `Content/KeepersLight/Fonts/`.

| Font | Used for | Source |
|---|---|---|
| Cinzel | Titles | https://github.com/google/fonts/tree/main/ofl/cinzel |
| EB Garamond | Text and radio lines | https://github.com/google/fonts/tree/main/ofl/ebgaramond |

## Original

The island, sea, lighthouse, shed, floodlight mast, breaker box, steamer, the small boat and its sailor with a lantern (`Tools/blender/build_vessels.py`), rain and the creature are original, made by the scripts in `Tools/blender/`. The one that does not burn wears the creature's body with a hide material of its own, `M_Soaked`, written in `Tools/materials.py`. The fire, smoke and explosion sheets are original too: simulated and rendered by `Tools/blender/build_vfx.py`. The sky, the lighthouse beams and the effect materials are written in `Tools/build_effects.py` and `Tools/materials.py`. So are the pose of the keeper's hands, their glove detail and the oilskin sleeves; the hand underneath is listed above. All sounds are synthesized by `Tools/make_sounds.py`. The wreck of the *Constance*, her sea chest, the reef and the sandbar are original, modelled by `Tools/blender/build_wreck.py`, with their materials written in `Tools/import_wreck.py`; those materials draw on the Poly Haven planks, rusty metal, mossy rock and sand listed above, and the boulders round the reef are the Poly Haven `rock_moss_set_01` and `boulder_01`. They are covered by this repository's license.

The cloud material and the plain shapes used by the effects come with Unreal Engine and are referenced, not copied.
