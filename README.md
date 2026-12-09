# Keeper's Light

A realistic first-person survival game on a small lighthouse island. Something comes out of the sea after dark, and only light keeps it away. Survive three nights.

**Status:** early prototype. The whole loop is playable from source, with scanned rocks and props, a modelled lighthouse and creature, a moving sea and night storms. There is no packaged build yet.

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

## Playing the prototype

Open the project and press *Play*, or run the editor with `-game`.

| Key | Action |
|---|---|
| WASD, mouse | Move and look |
| Shift | Run |
| E | Take, repair, add fuel or wood |
| F | Flashlight |
| R | Start again after the run ends |
| Esc | Quit |

By day, collect wood, fuel and scrap. Three scrap repair the generator beside the lighthouse, and fuel keeps it running. Wood feeds the three barrel fires. By night, stay in the light.

## Tests

Rule tests run headless:

```
UnrealEditor-Cmd.exe KeepersLight.uproject -ExecCmds="Automation RunTests KeepersLight; Quit" -unattended -nullrhi
```

A scripted run in the real game is started with `-game -KeeperSmoke` (a winning run) or `-game -KeeperSmokeLose`. Results are `SMOKE PASS` and `SMOKE FAIL` lines in the log, ending with `SMOKE DONE failures=N`, and screenshots land in `Saved/Smoke/`.

`-game -KeeperTour -KeeperDay=900 -KeeperNight=900` flies a camera round the island by day and night and saves pictures to `Saved/Tour/`.

## Art pipeline

The imported art is committed, so you only need this to change it. Close the editor and run:

```
powershell -File Tools\rebuild_art.ps1 -Engine "<path to UE_5.8>"
```

It downloads the CC0 sources (about 300 MB, Python 3 needed), builds the original models with Blender 5.3, imports everything, builds the materials and regenerates the map. `Tools/island_shape.py` is the one place that defines the shape of the island.

## Tech

- Unreal Engine 5.8, Windows PC
- Blender for original models
- Large binary files are stored with Git LFS, so run `git lfs install` before cloning

## Building

1. Install Unreal Engine 5.8, Visual Studio 2022 with the C++ game development tools, and Git LFS.
2. Run `git lfs install`, then clone the repository.
3. Open `KeepersLight.uproject` and let Unreal build the module.

The project enables Epic's experimental Unreal MCP plugin for the editor only, so an AI agent can drive it. It is not part of the game build. Its server stays off unless you turn on *Auto Start Server* in Editor Preferences or pass `-ModelContextProtocolStartServer`.

## Assets and licenses

The code and original assets in this repository are released under the [MIT License](LICENSE).

Third-party assets that may not be redistributed (for example from Fab or Unreal Engine template content) are not included. They live in folders that Git ignores, such as `Content/Fab/` and `Content/ThirdParty/`. Every third-party asset is listed in [docs/assets.md](docs/assets.md).

Unreal Engine itself is covered by Epic's license, not by this repository's.
