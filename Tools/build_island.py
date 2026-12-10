"""Builds the island map from the imported art. Safe to run again: it rebuilds it.

Run import_art.py first, then with the editor closed:
  UnrealEditor.exe KeepersLight.uproject -ExecutePythonScript=Tools/build_island.py
(pass an absolute path to the script).
"""
import math
import os
import random
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import island_shape as shape  # noqa: E402

MAP = "/Game/KeepersLight/Maps/Island"
ART = "/Game/KeepersLight/Art"

library = unreal.EditorAssetLibrary
registry = unreal.AssetRegistryHelpers.get_asset_registry()

LIGHTHOUSE = (900, 0)
GENERATOR = (250, -520)
SHED = shape.SHED
LAMPS = [(-900, 900), (-1500, -800), (400, 1800)]
# Drums of lamp spirit on the ways up from the sea, and one by the generator.
KEGS = [(700, -480), (-1750, 120), (-100, -1500), (1550, -750), (-250, 1800), (1650, 300)]
START = (-700, 0)
PICKUPS = {
    "WOOD": [(-1100, 300), (-300, 1300), (-2200, 600), (-1800, -1400), (600, -1700),
             (1900, 900), (-600, -2300), (1400, 2300), (-2700, -300), (100, 2900)],
    "FUEL": [(120, -700), (2300, -600), (-2000, 1900), (900, -2600), (-3000, 900)],
    "SCRAP": [(-200, -650), (-1300, -300), (1700, -1300), (-900, 2300), (2500, 1400), (-2300, -1900)],
}
# Spots the smoke test stands on.
TEST_SPOTS = [(-2600, -1200), (-2100, -1200), (-150, -250)]
PIER_ANGLE = math.pi
# Where the breaker box sits on the tower: degrees round it and distance from its axis.
FUSE_ANGLE = 219.0
FUSE_RADIUS = 261.0


def waterline(angle):
    return shape.coast_radius(angle) - 320


def polar(angle, radius):
    return math.cos(angle) * radius, math.sin(angle) * radius


def key_points():
    return [LIGHTHOUSE, GENERATOR, START] + LAMPS + KEGS + TEST_SPOTS + [p for group in PICKUPS.values() for p in group]


def clear_of(x, y, points, distance):
    return all(math.hypot(x - px, y - py) >= distance for px, py in points)


def scan(asset, part=None):
    path = "%s/Scans/%s/%s/StaticMeshes/%s" % (ART, asset, asset, part or asset)
    mesh = library.load_asset(path)
    if mesh is None:
        raise RuntimeError("Missing " + path)
    return mesh


def parts_of(asset):
    folder = "%s/Scans/%s" % (ART, asset)
    registry.scan_paths_synchronous([folder], True)
    names = [str(d.package_name) for d in registry.get_assets_by_path(folder, recursive=True)
             if str(d.asset_class_path.asset_name) == "StaticMesh"]
    return [library.load_asset(name) for name in sorted(names)]


class Level:
    def __init__(self):
        levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
        self.actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
        if library.does_asset_exist(MAP):
            levels.load_level(MAP)
            for actor in self.actors.get_all_level_actors():
                self.actors.destroy_actor(actor)
        elif not levels.new_level(MAP):
            raise RuntimeError("Could not create " + MAP)
        self.levels = levels

    def spawn(self, class_name, label, x, y, z, yaw=0.0, folder="Game"):
        actor_class = unreal.load_class(None, "/Script/KeepersLight." + class_name)
        actor = self.actors.spawn_actor_from_class(actor_class, unreal.Vector(x, y, z),
                                                   unreal.Rotator(roll=0.0, pitch=0.0, yaw=yaw))
        actor.set_actor_label(label)
        actor.set_folder_path(folder)
        return actor

    def mesh(self, mesh, location, yaw=0.0, scale=1.0, folder="Dressing", collide=True, shadow=True,
             pitch=0.0, roll=0.0):
        actor = self.actors.spawn_actor_from_class(
            unreal.StaticMeshActor, unreal.Vector(*location), unreal.Rotator(roll=roll, pitch=pitch, yaw=yaw))
        actor.set_folder_path(folder)
        actor.set_actor_label(mesh.get_name())
        component = actor.static_mesh_component
        component.set_static_mesh(mesh)
        actor.set_actor_scale3d(unreal.Vector(scale, scale, scale))
        if not collide:
            component.set_collision_profile_name("NoCollision")
        component.set_cast_shadow(shadow)
        return actor

    def rest(self, mesh, x, y, yaw=0.0, scale=1.0, sink=0.15, z=None, **options):
        """Puts the middle of a mesh at (x, y), settled into the ground by a share of its height."""
        box = mesh.get_bounding_box()
        cx, cy = (box.min.x + box.max.x) / 2 * scale, (box.min.y + box.max.y) / 2 * scale
        turn = math.radians(yaw)
        ox = cx * math.cos(turn) - cy * math.sin(turn)
        oy = cx * math.sin(turn) + cy * math.cos(turn)
        ground = shape.height(x, y) if z is None else z
        bottom = box.min.z * scale + (box.max.z - box.min.z) * scale * sink
        return self.mesh(mesh, (x - ox, y - oy, ground - bottom), yaw, scale, **options)


def gameplay(level):
    level.spawn("KeeperSky", "Sky", 0, 0, 0)
    level.spawn("KeeperLighthouse", "Lighthouse", *LIGHTHOUSE, shape.height(*LIGHTHOUSE))
    level.spawn("KeeperGenerator", "Generator", *GENERATOR, shape.height(*GENERATOR) - 2)
    # The breaker hangs on the tower wall, on the side that faces the generator.
    angle = math.radians(FUSE_ANGLE)
    fx, fy = polar(angle, FUSE_RADIUS)
    level.spawn("KeeperFuseBox", "FuseBox", LIGHTHOUSE[0] + fx, LIGHTHOUSE[1] + fy,
                shape.height(*LIGHTHOUSE) + 165, yaw=FUSE_ANGLE)
    # The harbour's set stands on a crate in the shed; see dressing().
    level.spawn("KeeperRadio", "Radio", 400, -775, shape.height(400, -775) + 48)
    # The workbench is part of the shed's mesh; this makes its top usable.
    level.spawn("KeeperBench", "Workbench", SHED[0] - 190, SHED[1] + 36, shape.height(*SHED) - shape.SHED_SINK + 96)
    for index, (x, y) in enumerate(LAMPS):
        level.spawn("KeeperLamp", "FireBarrel%d" % (index + 1), x, y, shape.height(x, y) - 3)
    for index, (x, y) in enumerate(KEGS):
        level.spawn("KeeperKeg", "Keg%d" % (index + 1), x, y, shape.height(x, y) - 3, yaw=(index * 131) % 360)
    for kind, positions in PICKUPS.items():
        for index, (x, y) in enumerate(positions):
            pickup = level.spawn("KeeperPickup", "%s%d" % (kind.title(), index + 1), x, y,
                                 shape.height(x, y), yaw=(index * 67) % 360, folder="Pickups")
            pickup.set_editor_property("resource", getattr(unreal.KeeperResource, kind))
            # Run construction again so it shows the right pieces.
            pickup.set_actor_location(pickup.get_actor_location(), False, False)

    start = level.actors.spawn_actor_from_class(
        unreal.PlayerStart, unreal.Vector(START[0], START[1], shape.height(*START) + 100))
    start.set_actor_label("PlayerStart")


def land_and_sea(level):
    island = library.load_asset(ART + "/Meshes/SM_Island")
    level.mesh(island, (0, 0, 0), folder="Land")
    sea = library.load_asset(ART + "/Meshes/SM_Sea")
    level.mesh(sea, (0, 0, shape.SEA_LEVEL), folder="Land", collide=False, shadow=False)


def dressing(level):
    ground = shape.height

    shed = library.load_asset(ART + "/Meshes/SM_Shed")
    level.mesh(shed, (SHED[0], SHED[1], ground(*SHED) - shape.SHED_SINK))
    # A cold lantern on the workbench.
    for part in parts_of("Lantern_01"):
        level.mesh(part, (SHED[0] - 160, SHED[1] + 40, ground(*SHED) + 91), yaw=75, collide=False)

    level.rest(scan("barrel_03"), 470, -770, yaw=20, sink=0.02)
    level.rest(scan("barrel_03"), 540, -720, yaw=140, sink=0.02)
    level.rest(scan("barrel_03"), 575, -815, yaw=60, sink=0.02)
    for part in parts_of("wooden_crate_01"):
        level.mesh(part, (400, -775, ground(400, -775)), yaw=12)
    for part in parts_of("wooden_crate_02"):
        level.mesh(part, (590, -610, ground(590, -610) - 2), yaw=104)
    level.mesh(scan("old_tyre"), (-40, -575, ground(-40, -575) + 27), yaw=80, roll=8)
    # The set the harbour calls on, on top of the first crate.
    for part in parts_of("vintage_radio_transceiver"):
        level.mesh(part, (400, -775, ground(400, -775) + 34), yaw=12, collide=False)

    # On the tower: a lifebuoy beside the door and a lantern on the step.
    angle = math.radians(146)
    buoy = polar(angle, 268)
    level.mesh(scan("lifebuoy"), (LIGHTHOUSE[0] + buoy[0], LIGHTHOUSE[1] + buoy[1], ground(*LIGHTHOUSE) + 200),
               yaw=math.degrees(angle) - 90, collide=False)
    for part in parts_of("Lantern_01"):
        level.mesh(part, (LIGHTHOUSE[0] - 365, 82, ground(*LIGHTHOUSE) + 69), yaw=30, collide=False)

    # The landing stage the supply boat no longer visits.
    for part in ("section_01", "section_02", "section_03", "section_04"):
        level.mesh(scan("modular_wooden_pier", "modular_wooden_pier_" + part), (-3300, 0, -150),
                   yaw=-90, folder="Pier")
    level.rest(scan("ocean_buoy"), -5600, 1300, z=shape.SEA_LEVEL, sink=0.3, roll=6, folder="Sea")

    level.rest(scan("dead_tree_trunk"), -1750, 1450, yaw=35, sink=0.2)
    level.rest(scan("dead_tree_trunk_02"), 1500, -2150, yaw=-60, sink=0.25)
    level.rest(scan("tree_stump_01"), -380, -1500, yaw=10, sink=0.25)
    level.rest(scan("tree_stump_01"), 1850, 1950, yaw=200, scale=0.8, sink=0.25)
    level.rest(scan("dead_tree_trunk"), 2600, 300, yaw=100, scale=0.8, sink=0.2)


def shore(level, rng):
    big = [scan("coast_rocks_05"), scan("coast_land_rocks_02")]
    small = [scan("boulder_01")] + parts_of("rock_moss_set_01")

    clusters = 30
    for index in range(clusters):
        angle = index / clusters * math.tau + rng.uniform(-0.07, 0.07)
        off_pier = abs(math.atan2(math.sin(angle - PIER_ANGLE), math.cos(angle - PIER_ANGLE)))
        if off_pier < 0.2:
            continue
        radius = waterline(angle) + rng.uniform(-40, 220)
        x, y = polar(angle, radius)
        mesh = rng.choice(big)
        scale = rng.uniform(0.9, 1.5) if mesh == big[0] else rng.uniform(0.55, 0.85)
        level.rest(mesh, x, y, yaw=rng.uniform(0, 360), scale=scale, sink=rng.uniform(0.2, 0.4),
                   z=max(shape.height(x, y), shape.SEA_LEVEL - 40), folder="Shore")
        for _ in range(rng.randint(2, 5)):
            a = angle + rng.uniform(-0.09, 0.09)
            sx, sy = polar(a, waterline(a) + rng.uniform(-170, 330))
            if not clear_of(sx, sy, key_points(), 260):
                continue
            level.rest(rng.choice(small), sx, sy, yaw=rng.uniform(0, 360), scale=rng.uniform(0.35, 1.1),
                       sink=rng.uniform(0.2, 0.45), folder="Shore")

    # Flat rock shelves running out into the water.
    for angle, scale, out in ((0.55, 0.22, 330), (1.9, 0.17, 280), (4.1, 0.2, 360), (5.4, 0.16, 250)):
        x, y = polar(angle, waterline(angle) + out)
        level.rest(scan("coast_rocks_01"), x, y, yaw=math.degrees(angle) + 90, scale=scale, sink=0.5,
                   z=shape.SEA_LEVEL, folder="Shore")

    # Skerries: heaps of big rock standing out of the sea.
    for angle, radius, size in ((0.1, 6600, 1.0), (0.75, 9800, 2.1), (1.35, 6200, 0.8), (2.35, 14500, 3.0),
                                (2.75, 5300, 0.6), (3.75, 7200, 1.2), (4.35, 11500, 2.4), (5.9, 5700, 0.9)):
        cx, cy = polar(angle, radius)
        for index in range(7):
            spread = 330 * size * (0.0 if index == 0 else 1.0)
            x, y = cx + rng.uniform(-spread, spread), cy + rng.uniform(-spread, spread)
            mesh = rng.choice(small)
            box = mesh.get_bounding_box()
            tall = max(1.0, box.max.z - box.min.z)
            height = (520 if index == 0 else rng.uniform(110, 330)) * size
            level.rest(mesh, x, y, yaw=rng.uniform(0, 360), scale=height / tall, sink=rng.uniform(0.25, 0.45),
                       z=shape.SEA_LEVEL, folder="Sea")
    # One long headland on the horizon.
    x, y = polar(2.05, 24000)
    level.rest(scan("coastal_cliff_01"), x, y, yaw=math.degrees(2.05) + 75, scale=1.1, sink=0.2,
               z=shape.SEA_LEVEL, folder="Sea")


def inland_rocks(level, rng):
    rocks = [scan("boulder_01")] + parts_of("rock_moss_set_01")
    taken = key_points() + [SHED, (-3300, 0)]
    placed = 0
    while placed < 26:
        x, y = polar(rng.uniform(0, math.tau), rng.uniform(1000, 3150))
        if not clear_of(x, y, taken, 400):
            continue
        level.rest(rng.choice(rocks), x, y, yaw=rng.uniform(0, 360), scale=rng.uniform(0.35, 1.05),
                   sink=rng.uniform(0.25, 0.45), folder="Rocks")
        taken.append((x, y))
        placed += 1


def scatter(level, label, meshes, spots, rng, scales, cull, shadow, sink=0.0):
    """spots is a list of (x, y); each gets one of the meshes."""
    placed = [[] for _ in meshes]
    for x, y in spots:
        choice = rng.randrange(len(meshes))
        box = meshes[choice].get_bounding_box()
        scale = rng.uniform(*scales)
        yaw = rng.uniform(0, 360)
        turn = math.radians(yaw)
        cx, cy = (box.min.x + box.max.x) / 2 * scale, (box.min.y + box.max.y) / 2 * scale
        location = unreal.Vector(x - (cx * math.cos(turn) - cy * math.sin(turn)),
                                 y - (cx * math.sin(turn) + cy * math.cos(turn)),
                                 shape.height(x, y) - sink * scale)
        placed[choice].append(unreal.Transform(location=location, rotation=unreal.Rotator(0, 0, yaw),
                                               scale=unreal.Vector(scale, scale, scale)))
    for index, (mesh, transforms) in enumerate(zip(meshes, placed)):
        if transforms:
            actor = level.spawn("KeeperScatter", "%s%d" % (label, index), 0, 0, 0, folder="Scatter")
            actor.fill(mesh, transforms, cull, shadow)


def vegetation(level, rng):
    short = parts_of("grass_medium_01")
    tall = parts_of("grass_medium_02")

    def spots(count, threshold, spread):
        found = []
        while len(found) < count:
            # Tufts gather in patches, thick where the noise is high.
            x, y = rng.uniform(-4000, 4000), rng.uniform(-4000, 4000)
            if math.hypot(x, y) > shape.coast_radius(math.atan2(y, x)) - 820:
                continue
            if shape.noise(x / 420.0 + spread, y / 420.0 - spread) < threshold:
                continue
            if math.hypot(x - LIGHTHOUSE[0], y - LIGHTHOUSE[1]) < 420 or math.hypot(x - 150, y + 640) < 400:
                continue
            # Nothing grows up through the shed floor.
            across, depth = x - SHED[0], y - SHED[1]
            if shape.ROOF_ACROSS[0] - 40 < across < shape.ROOF_ACROSS[1] + 40 and shape.ROOF_DEPTH[0] - 40 < depth < shape.ROOF_DEPTH[1] + 40:
                continue
            if not clear_of(x, y, LAMPS, 170) or not clear_of(x, y, [p for g in PICKUPS.values() for p in g], 85):
                continue
            # The worn paths stay bare, with a ragged edge.
            if shape.path_distance(x, y) < rng.uniform(45, 130):
                continue
            found.append((x, y))
        return found

    scatter(level, "Grass", short, spots(15000, -0.2, 3.0), rng, (1.4, 2.7), 6500, True, sink=1.5)
    scatter(level, "TallGrass", tall, spots(4200, 0.08, 11.0), rng, (1.1, 2.3), 8000, True, sink=1.5)

    pebbles = [scan("rock_07"), scan("rock_09")]

    def beach(count, near, far, usual):
        found = []
        while len(found) < count:
            angle = rng.uniform(0, math.tau)
            x, y = polar(angle, waterline(angle) + rng.triangular(near, far, usual))
            # Drifts and bare patches, so no line follows the water.
            if shape.noise(x / 170.0, y / 170.0) < rng.uniform(-0.45, 0.35):
                continue
            found.append((x, y))
        return found

    # Mostly gravel pressed into the ground, with the odd larger stone further up.
    scatter(level, "Shingle", pebbles, beach(7500, -620, 130, -130), rng, (0.14, 0.46), 3500, False, sink=5.0)
    scatter(level, "Cobble", pebbles, beach(420, -700, 60, -260), rng, (0.6, 1.3), 6000, True, sink=6.0)


def main():
    rng = random.Random(7)
    level = Level()
    land_and_sea(level)
    gameplay(level)
    dressing(level)
    shore(level, rng)
    inland_rocks(level, rng)
    vegetation(level, rng)
    if not level.levels.save_current_level():
        raise RuntimeError("Could not save " + MAP)
    unreal.log("KEEPER_ISLAND_BUILT actors=%d" % len(level.actors.get_all_level_actors()))


main()
