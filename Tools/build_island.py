"""Builds the placeholder island map. Safe to run again: it replaces what it made.

Run with the editor closed:
  UnrealEditor.exe KeepersLight.uproject -ExecutePythonScript=Tools/build_island.py
(pass an absolute path to the script).
"""
import math
import random

import unreal

ROOT = "/Game/KeepersLight"
MAP = ROOT + "/Maps/Island"
MATERIALS = ROOT + "/Materials"

GROUND_TOP = 100.0
ISLAND_RADIUS = 4000.0
SEA_LEVEL = 40.0

assets = unreal.AssetToolsHelpers.get_asset_tools()
library = unreal.EditorAssetLibrary
editing = unreal.MaterialEditingLibrary


def make_surface_material():
    path = MATERIALS + "/M_Surface"
    if library.does_asset_exist(path):
        return library.load_asset(path)
    material = assets.create_asset("M_Surface", MATERIALS, unreal.Material, unreal.MaterialFactoryNew())
    color = editing.create_material_expression(material, unreal.MaterialExpressionVectorParameter, -400, 0)
    color.set_editor_property("parameter_name", "Color")
    editing.connect_material_property(color, "", unreal.MaterialProperty.MP_BASE_COLOR)
    rough = editing.create_material_expression(material, unreal.MaterialExpressionScalarParameter, -400, 250)
    rough.set_editor_property("parameter_name", "Roughness")
    rough.set_editor_property("default_value", 0.8)
    editing.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    editing.recompile_material(material)
    library.save_loaded_asset(material)
    return material


def make_instance(name, parent, color, roughness):
    path = MATERIALS + "/" + name
    if library.does_asset_exist(path):
        instance = library.load_asset(path)
    else:
        instance = assets.create_asset(name, MATERIALS, unreal.MaterialInstanceConstant,
                                       unreal.MaterialInstanceConstantFactoryNew())
    editing.set_material_instance_parent(instance, parent)
    editing.set_material_instance_vector_parameter_value(instance, "Color", unreal.LinearColor(*color))
    editing.set_material_instance_scalar_parameter_value(instance, "Roughness", roughness)
    library.save_loaded_asset(instance)
    return instance


def main():
    surface = make_surface_material()
    ground = make_instance("MI_Ground", surface, (0.045, 0.045, 0.032, 1.0), 0.9)
    rock = make_instance("MI_Rock", surface, (0.028, 0.029, 0.032, 1.0), 0.6)
    sea = make_instance("MI_Sea", surface, (0.004, 0.012, 0.018, 1.0), 0.12)
    wall = make_instance("MI_Wall", surface, (0.16, 0.11, 0.08, 1.0), 0.85)

    levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    if library.does_asset_exist(MAP):
        library.delete_asset(MAP)
    if not levels.new_level(MAP):
        raise RuntimeError("Could not create " + MAP)

    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    meshes = {name: library.load_asset("/Engine/BasicShapes/" + name)
              for name in ("Cube", "Cylinder", "Sphere", "Plane")}

    def prop(label, shape, location, size, material, yaw=0.0, collide=True):
        actor = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(*location),
                                              unreal.Rotator(roll=0.0, pitch=0.0, yaw=yaw))
        actor.set_actor_label(label)
        component = actor.static_mesh_component
        component.set_static_mesh(meshes[shape])
        component.set_material(0, material)
        actor.set_actor_scale3d(unreal.Vector(size[0] / 100.0, size[1] / 100.0, size[2] / 100.0))
        if not collide:
            component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        return actor

    def spawn(class_name, label, x, y, z=GROUND_TOP, yaw=0.0):
        actor_class = unreal.load_class(None, "/Script/KeepersLight." + class_name)
        actor = actors.spawn_actor_from_class(actor_class, unreal.Vector(x, y, z),
                                              unreal.Rotator(roll=0.0, pitch=0.0, yaw=yaw))
        actor.set_actor_label(label)
        return actor

    prop("Island", "Cylinder", (0, 0, GROUND_TOP - 150), (ISLAND_RADIUS * 2, ISLAND_RADIUS * 2, 300), ground)
    prop("Sea", "Plane", (0, 0, SEA_LEVEL), (200000, 200000, 100), sea, collide=False)

    spawn("KeeperSky", "Sky", 0, 0, 0)
    spawn("KeeperLighthouse", "Lighthouse", 900, 0)
    spawn("KeeperGenerator", "Generator", 250, -520)

    for index, (x, y) in enumerate([(-900, 900), (-1500, -800), (400, 1800)]):
        spawn("KeeperLamp", "FireBasket%d" % (index + 1), x, y)

    # Shed ruin beside the generator.
    prop("ShedWallBack", "Cube", (250, -820, GROUND_TOP + 130), (520, 30, 260), wall)
    prop("ShedWallSide", "Cube", (-20, -690, GROUND_TOP + 100), (30, 290, 200), wall)

    pickups = {
        "WOOD": [(-1100, 300), (-300, 1300), (-2200, 600), (-1800, -1400), (600, -1700),
                 (1900, 900), (-600, -2300), (1400, 2300), (-2700, -300), (100, 2900)],
        "FUEL": [(120, -700), (2300, -600), (-2000, 1900), (900, -2600), (-3000, 900)],
        "SCRAP": [(-200, -650), (-1300, -300), (1700, -1300), (-900, 2300), (2500, 1400), (-2300, -1900)],
    }
    for kind, positions in pickups.items():
        for index, (x, y) in enumerate(positions):
            pickup = spawn("KeeperPickup", "%s%d" % (kind.title(), index + 1), x, y, yaw=(index * 67) % 360)
            pickup.set_editor_property("resource", getattr(unreal.KeeperResource, kind))

    rng = random.Random(7)
    keep_clear = [(900, 0), (250, -520), (-900, 900), (-1500, -800), (400, 1800), (-700, 0)]
    keep_clear += [p for positions in pickups.values() for p in positions]

    # A broken ring of rocks along the shore, then a few boulders inland.
    for index in range(70):
        angle = index / 70.0 * math.tau + rng.uniform(-0.04, 0.04)
        radius = rng.uniform(ISLAND_RADIUS - 150, ISLAND_RADIUS + 150)
        size = (rng.uniform(220, 560), rng.uniform(220, 560), rng.uniform(120, 380))
        prop("ShoreRock%d" % index, "Sphere",
             (math.cos(angle) * radius, math.sin(angle) * radius, GROUND_TOP - 20),
             size, rock, yaw=rng.uniform(0, 360))

    placed = 0
    while placed < 22:
        angle, radius = rng.uniform(0, math.tau), rng.uniform(900, 3200)
        x, y = math.cos(angle) * radius, math.sin(angle) * radius
        if any(math.hypot(x - cx, y - cy) < 420 for cx, cy in keep_clear):
            continue
        size = (rng.uniform(120, 320), rng.uniform(120, 320), rng.uniform(90, 260))
        prop("Boulder%d" % placed, "Sphere", (x, y, GROUND_TOP), size, rock, yaw=rng.uniform(0, 360))
        placed += 1

    start = actors.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(-700, 0, GROUND_TOP + 100))
    start.set_actor_label("PlayerStart")

    if not levels.save_current_level():
        raise RuntimeError("Could not save " + MAP)
    unreal.log("KEEPER_ISLAND_BUILT actors=%d" % len(actors.get_all_level_actors()))


main()
