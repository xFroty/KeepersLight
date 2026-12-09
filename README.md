# Keeper's Light

A realistic first-person survival game on a small lighthouse island. Something comes out of the sea after dark, and only light keeps it away. Survive three nights.

**Status:** pre-production. There is no playable build yet.

## Planned for the first version

- A small island with a lighthouse
- First-person movement and a flashlight
- Day and night cycle, fog, rain and sea
- Gathering wood, fuel and scrap
- A generator and lamps that run out of fuel
- A creature that attacks in darkness and avoids light
- Three nights, win and lose states, main menu
- Ambient and creature sounds

Not in the first version: base building, hunger, deep crafting, save games, multiplayer.

## Tech

- Unreal Engine 5.8, Windows PC
- Blender for original models
- Large binary files are stored with Git LFS, so run `git lfs install` before cloning

## Assets and licenses

The code and original assets in this repository are released under the [MIT License](LICENSE).

Third-party assets that may not be redistributed (for example from Fab or Unreal Engine template content) are not included. They live in folders that Git ignores, such as `Content/Fab/` and `Content/ThirdParty/`. Every third-party asset is listed in [docs/assets.md](docs/assets.md).

Unreal Engine itself is covered by Epic's license, not by this repository's.
