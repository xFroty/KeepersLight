# Keeper's Light

![Keeper's Light](docs/screenshots/banner.jpg)

A first-person survival game on a small lighthouse island. Three nights, one lamp, and something in the water that cannot bear the light.

By day you scavenge wood, fuel and scrap and get the old generator running. By night the storm comes in, the drowned come ashore, and the great lamp has to keep turning: on the third night the *Marigold* passes the rocks with forty-one people aboard.

| | |
|---|---|
| ![The generator yard by day](docs/screenshots/yard.jpg) | ![One of the drowned in the torch beam](docs/screenshots/creature.jpg) |
| ![Barrel fires holding the dark back](docs/screenshots/fire.jpg) | ![The Marigold on the last night](docs/screenshots/ship.jpg) |
| ![A keg of lamp spirit going up](docs/screenshots/blast.jpg) | ![The great lamp turning](docs/screenshots/beam.jpg) |

**Status:** playable from start to finish. Unreal Engine 5.8, Windows.

It uses Lumen and Nanite, so it wants a DirectX 12 graphics card. It is developed on an RTX 3070 Ti, where it runs well above 60 fps at 1080p; on weaker machines lower the graphics quality in the settings.

## Download

Get `KeepersLight-Windows.zip` from the [latest release](https://github.com/xFroty/KeepersLight/releases/latest), unzip it anywhere and run `KeepersLight.exe`. It needs 64-bit Windows 10 or 11.

The program is not code-signed, so Windows may warn that its publisher is unknown: choose *More info*, then *Run anyway*.

## How to play

- **Day.** Gather resources around the island. Three scrap repair the generator beside the shed, fuel fills its tank, wood feeds the three barrel fires. At the workbench in the shed, one scrap and one can of fuel make three flares. Done early? The radio lets you rest until dusk.
- **Night.** The drowned come ashore in waves, and the game says from which side. They will not step into light, but they will not wait for ever either: keep one waiting and it rushes you. Lightning trips the breaker on the tower wall and seawater stalls the generator. If the lamp stays dark too long, the ship strikes. And one of them does not burn: it moves only in the dark, so keep your light on it.
- **The calls.** Now and then at night the radio brings a vessel in distress. Some are boats. Some only look like one. See below.
- **Low water.** In the middle of each night the tide draws out and a bar of sand stands up from the east shore, beside the pier, to the wreck of the *Constance*. Her sea chest, once a night, holds flares (or fuel, if your pockets are full of them) and one more upgrade. It is dark out there, and the drowned stir when you come near. The radio warns you before the water returns: stay too long, or step off the sand into the sea, and it hurts you and throws you back up the beach. With the tide in there is no going aboard: try it from the end of the pier or by any other way and the sea puts you back on the beach.
- **Dawn.** Something washes up: pick one of three upgrades (a wider lens, thicker oilskin, more flares and so on).
- **Survive three nights.** Each one is worse than the last, and something much bigger comes on the third.

### The great lamp and the calls from the water

Press E at the tower door to take the lamp while the generator powers it. You look out from the gallery and the mouse turns the lamp, all the way round; your body stays at the door, and a blow there throws you off. E lets go.

A call comes once on the first night and twice on the others, and waits forty seconds. From the island every vessel is a dark boat showing three lamps. Hold the light on it for two seconds to see who is aboard: on a real boat a sailor waves a lantern; on a false one the drowned stand motionless on the deck. Then decide.

| | Real boat | False lamps |
|---|---|---|
| Guide it in (G) | A crate washes ashore: three flares and a can of fuel | A strong party lands from that side |
| Burn it (hold the beam on it) | No reward, and the lamp is allowed twelve seconds less of dark that night | It comes apart and leaves a flare |
| Leave it | Her stores are lost | A few drift ashore anyway |

Dark from a burnt-out lamp counts against the ship like any other.

### Fighting back

| Weapon | What it does |
|---|---|
| Torch | Drives them off. Hold the right mouse button to draw it into a narrow beam that burns them, at eight times the drain: a full cell is about four minutes of torch or half a minute of beam |
| The great lamp | Taken at the tower door. Its narrowed beam burns them anywhere you can see them, but eight seconds of it burns the lamp out for six |
| Flare pistol | One flare destroys a common one, and leaves a circle of light where it lands |
| Fire barrels | A burning barrel burns whatever steps in. Shoot a flare into one and it goes up all at once, lit or not |
| Kegs of lamp spirit | The red barrels with the warning sign. A flare sets one off: stand well back |

| Creature | Habits |
|---|---|
| Drowned | Hunts you. Afraid of light |
| Skitter | Small, quick, frail, comes in packs |
| Brute | Does not care about the light. Goes for the generator |
| The Captain | The third night. Goes for the breaker and calls others up |
| The one that does not burn | There is only one. Any light stops it dead, and nothing hurts it. In the dark it walks at you and does not stop. Your torch holds it for as long as you keep it on; a fire or a lamp left standing holds it only for a few seconds, then it goes under and comes up somewhere else. Its blow is the heaviest there is; then it goes back to the sea, and after the first night it comes again |

| Key | Action |
|---|---|
| WASD, mouse | Move and look |
| Shift | Run (until you are out of breath) |
| Space | Jump |
| E | Take, pour fuel, feed a fire, take or leave the great lamp; hold to repair, crank, reset, pack flares, rest and force the sea chest |
| F | Torch on and off (charges by day, fastest beside the running generator) |
| Right mouse, held | Focused beam, of the torch or of the great lamp |
| G | At the great lamp, guide a vessel in |
| Left mouse | Fire a flare |
| 1, 2, 3 | Take an upgrade, at dawn or from the sea chest |
| Esc or P | Pause, settings |
| R | Try again after the run ends |

There are three difficulties: *Calm*, *Keeper* (the default) and *Storm*, which change how fast and hard the drowned come at you, how long they stay frightened and how long the lamp may be dark. Settings also cover mouse sensitivity, invert Y, volume, field of view, brightness, graphics quality, window mode and vertical sync. Switching to another window pauses the game. A whole run takes about a quarter of an hour.

## What was made from scratch, and what was not

### Made from scratch for this game

| What | Details |
|---|---|
| Models | The island, sea, lighthouse, shed, floodlight mast, breaker box, the steamer *Marigold*, the small boat that calls for help with its sailor and lantern, the wreck of the *Constance* with her sea chest, her reef and the sandbar, and rain. Built in Blender by the scripts in `Tools/blender/`, which also pose the keeper's hands, add the glove detail and make the oilskin sleeves. |
| The drowned | The creature: a dead sailor with a bare skull, showing ribs, torn coat, rope, weed and barnacles, plus its skeleton and idle, walk and attack animations. |
| The one that does not burn | The same body drawn out a third taller, with pale eyes and a black, water-logged hide material of its own (`Tools/materials.py`). |
| Fire, smoke and explosions | The fire of barrels, spilled spirit and flares, and the explosion's fireball, are real gas simulations run in Blender and rendered into animation sheets (`Tools/blender/build_vfx.py`). The game's own flame shader plays the fire sheet back as a volume, fits it to each fire and breaks it up with noise (`Tools/build_effects.py`). Smoke is a 3D volume that shaders compute from a block of noise made by `Tools/make_noise.py`; on a burning creature the flames follow its skeleton. The sparks, debris, scorch marks and the particle code are the game's own. |
| Sky, light and water | The night sky with its stars and moon, the lighthouse beams as lit cones of mist, the sea with its surf and its tide, the wet rock and sand off the shore with their line of foam, and the ground with its worn paths and rain puddles. |
| Sounds | All 42: weather, sea, thunder, footsteps, generator, fire, heartbeat, foghorn, the flare pistol, explosions, the creatures' voices and the rest. Synthesized by `Tools/make_sounds.py`, with no recordings or sample libraries. |
| Everything else | The C++ code, menus and HUD, materials, the layout of the map, the story and all text, and the icon and splash screen (taken from a frame of the game). |

### Taken from elsewhere

| What | From | License |
|---|---|---|
| 30 scanned models: cliffs and rocks, grass, dead wood, the generator, barrels, crates, jerrycan, toolbox, torch, radio, lantern, pier, buoy, lifebuoy, tyre | [Poly Haven](https://polyhaven.com) | CC0 |
| 7 surface textures: ground, sand, mossy rock, plaster, stone wall, rusty metal, planks | [Poly Haven](https://polyhaven.com) | CC0 |
| The hand the keeper's gloves are posed from: "Hand - Realistic" by Dan Ulrich | Blender Studio's [Human Base Meshes](https://www.blender.org/download/demo-files/) | CC0 |
| The flare pistol and its textures, by 3dmodelscc0 | [Free CC0 Guns & Explosives Pack](https://3dmodelscc0.itch.io/free-cc0-guns-explosives-pack) | CC0 |
| Typefaces Cinzel and EB Garamond | [Google Fonts](https://github.com/google/fonts) | SIL Open Font License |
| The engine, its lighting and atmosphere, the cloud material, plain shapes (flat cards for sparks, glows and the fireball, boxes for fire, smoke, the beams and splinters, spheres for the sky and floodlight lenses, cylinders for the flare shells on the workbench) and the small font on distance markers | Unreal Engine 5.8, referenced rather than copied into this repository | Epic's license |

Nothing here was paid for and nothing comes from Fab. Each downloaded asset is listed with its link in [docs/assets.md](docs/assets.md).

## Building from source

1. Install Unreal Engine 5.8, Visual Studio 2022 with the C++ game development tools, and Git LFS.
2. Run `git lfs install`, then clone the repository.
3. Open `KeepersLight.uproject` and let Unreal build the module.
4. Press *Play*, or run the editor with `-game`.

To make the standalone Windows build and zip it for players:

```
powershell -File Tools\package.ps1 -Engine "<path to UE_5.8>"
```

The zip lands in `..\KeepersLight-Builds\Shipping`, next to the project folder.

## Tests

Rule tests run headless:

```
UnrealEditor-Cmd.exe KeepersLight.uproject -ExecCmds="Automation RunTests KeepersLight; Quit" -unattended -nullrhi
```

A scripted run in the real game is started with `-game -KeeperSmoke` (a winning run) or `-game -KeeperSmokeLose`. Results are `SMOKE PASS` and `SMOKE FAIL` lines in the log, ending with `SMOKE DONE failures=N`, and screenshots land in `Saved/Smoke/`.

`-game -KeeperTour -KeeperTourTitle -KeeperDay=900 -KeeperNight=900` visits the title screen and then flies a camera round the island by day and night, saving pictures to `Saved/Tour/`. With `-KeeperTourFire` it visits only the fires instead: barrels, burning drowned of every size, a keg going up and a flare, several at consecutive moments, and logs the GPU time of each. With `-KeeperTourFilm -benchmark -fps=30` it films four of those fires frame by frame, to judge how they move. Adding `-KeeperProfileGpu` to the fire tour writes a `ProfileGPU` breakdown to the log at each stop, to see what a fire costs. With `-KeeperTourReel -benchmark -fps=30` it films a short night reel with the camera moving through each shot, one picture per frame, for cutting into a clip.
`-game -KeeperLampTour -KeeperNoMenu` works the great lamp through one night with vessels of both kinds, logs `LAMPTOUR PASS` and `LAMPTOUR FAIL` lines ending with `LAMPTOUR DONE failures=N`, and saves pictures to `Saved/LampTour/`.

`-game -KeeperWreck -KeeperNoMenu -KeeperDay=900` photographs the wreck by day and night, walks out to her chest and back, steps off the sand once and stays out once to be caught by the water. It logs `WRECK PASS` and `WRECK FAIL` lines ending with `WRECK DONE failures=N`, and screenshots land in `Saved/Wreck/`. The smoke runs and the bot switch the tide off.

`-game -KeeperBot -nullrhi -benchmark -fps=30` plays a whole run by itself, walking, aiming and holding the keys like a player, and logs `BOT` lines with how each day and night went. It is how balance is checked: add `-KeeperBotIdle` to confirm that doing nothing loses.

`-game -KeeperStalkerCheck -KeeperNoMenu` puts the one that does not burn through its rules, logs `STALKER PASS` and `STALKER FAIL` lines ending with `STALKER DONE failures=N`, and saves its picture to `Saved/Stalker/`.

`-KeeperNoMenu` skips the title screen, `-KeeperDay=` / `-KeeperNight=` set the length of the phases in seconds, and `-KeeperDifficulty=0..2` picks a difficulty.

## Art and sound pipeline

The imported art and sound are committed, so you only need this to change them. Close the editor and run:

```
powershell -File Tools\rebuild_art.ps1 -Engine "<path to UE_5.8>"
```

It downloads the CC0 sources (about 300 MB, Python 3 needed), builds the original models with Blender 5.3, imports everything, builds the materials and regenerates the map. `Tools/island_shape.py` is the one place that defines the shape of the island.

The wreck, her reef and the sandbar have a script of their own, which the full rebuild runs last. Alone it opens no window and touches nothing outside `Content/KeepersLight/Art/Wreck`: `powershell -File Tools\build_wreck.ps1 -Engine "<path to UE_5.8>"`. Where they lie is set in `Tools/wreck_shape.py` and repeated in `Source/KeepersLight/Rules/KeeperTide.h`.

The fire and explosion sheets `Tools/blender/sources/vfx_fire.png` and `vfx_explosion.png` are committed, because simulating them takes a good while (the explosion alone 10 to 15 minutes on an RTX 3070 Ti). To remake them, run `blender --background --python Tools/blender/build_vfx.py -- Saved\ArtSource\vfx` (add `fire` or `explosion` to make just one) and copy the `vfx_*.png` files over. The noise that smoke and the fire's detail are shaped from, `vfx_noise.png`, comes from `python Tools/make_noise.py` (needs numpy and Pillow). `-Only effects` on the rebuild script then rebuilds just the effect materials.

Sounds are synthesized by `python Tools/make_sounds.py Saved\ArtSource\sounds` (needs numpy) and imported with `Tools/import_audio.py`, run through the editor's `-ExecutePythonScript`.

The icon, the start-up splash and the banner above come from a shot of the game: save the tour's `00_poster` picture as `docs/screenshots/poster.jpg` and run `python Tools/make_branding.py` (needs Pillow).

## Layout

| Folder | Contents |
|---|---|
| `Source/KeepersLight/Rules` | Day clock, night waves, combat numbers, upgrades and creature decisions, free of the engine world so they can be tested |
| `Source/KeepersLight/World` | Lighthouse and its wheel, vessels, generator, breaker, fires, flares, kegs, workbench, pickups, the wreck and its tide, sky and weather, ship, sound |
| `Source/KeepersLight/Player` and `UI` | The keeper, settings, HUD and menus |
| `Source/KeepersLight/Creature` | The drowned and their kin |
| `Tools` | Everything that generates content |

Large binary files are stored with Git LFS.

The project enables Epic's experimental Unreal MCP plugin for the editor only, so an AI agent can drive it. It is not part of the game build. Its server stays off unless you turn on *Auto Start Server* in Editor Preferences or pass `-ModelContextProtocolStartServer`.

## Assets and licenses

The code and original assets in this repository are released under the [MIT License](LICENSE).

Third-party assets that may not be redistributed (for example from Fab or Unreal Engine template content) are not included. They live in folders that Git ignores, such as `Content/Fab/` and `Content/ThirdParty/`. Every third-party asset is listed in [docs/assets.md](docs/assets.md).

Unreal Engine itself is covered by Epic's license, not by this repository's.
