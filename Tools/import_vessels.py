"""Imports the boat and the sailor that Tools/blender/build_vessels.py models.

They wear materials import_art.py has already made, so run this after it. It
replaces only what is in Art/Vessels. Tools/rebuild_art.ps1 does both in order.
"""
import os

import unreal

PROJECT = os.path.abspath(unreal.Paths.project_dir())
SOURCE = os.path.join(PROJECT, "Saved", "ArtSource", "models")
ART = "/Game/KeepersLight/Art"
VESSELS = ART + "/Vessels"
PIECES = ("SM_Boat", "SM_Sailor", "SM_SailorArm")
SLOTS = {"ShipHull": "MI_ShipHull", "ShipWhite": "MI_ShipWhite", "ShipDeck": "MI_ShipDeck", "ShipLights": "M_ShipLights",
         "Wood": "MI_Wood", "Metal": "MI_Metal", "Sleeve": "M_Oilskin", "SleeveTrim": "M_OilskinTrim", "Glove": "M_Glove"}

tools = unreal.AssetToolsHelpers.get_asset_tools()
library = unreal.EditorAssetLibrary
registry = unreal.AssetRegistryHelpers.get_asset_registry()


def meshes_in(folder):
    registry.scan_paths_synchronous([folder], True)
    return sorted(str(data.package_name) for data in registry.get_assets_by_path(folder, recursive=True)
                  if str(data.asset_class_path.asset_name) == "StaticMesh")


def import_piece(name):
    staging = ART + "/Staging/" + name
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", os.path.join(SOURCE, name + ".glb"))
    task.set_editor_property("destination_path", staging)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", True)
    tools.import_asset_tasks([task])

    found = meshes_in(staging)
    if len(found) != 1:
        raise RuntimeError("%s imported as %s" % (name, found))
    target = VESSELS + "/" + name
    if library.does_asset_exist(target):
        library.delete_asset(target)
    if not library.rename_asset(found[0], target):
        raise RuntimeError("Could not move %s to %s" % (found[0], target))

    mesh = library.load_asset(target)
    for index, slot in enumerate(mesh.get_editor_property("static_materials")):
        wanted = str(slot.get_editor_property("material_slot_name"))
        material = library.load_asset(ART + "/Materials/" + SLOTS[wanted]) if wanted in SLOTS else None
        if not material:
            raise RuntimeError("%s has no material for slot %s" % (name, wanted))
        mesh.set_material(index, material)
    settings = mesh.get_editor_property("nanite_settings")
    settings.set_editor_property("enabled", False)
    mesh.set_editor_property("nanite_settings", settings)
    library.save_loaded_asset(mesh)
    library.delete_directory(staging)
    bounds = mesh.get_bounds()
    unreal.log("KEEPER_VESSEL %s origin %s extent %s" % (name, bounds.origin, bounds.box_extent))


for piece in PIECES:
    import_piece(piece)
unreal.log("KEEPER_VESSELS_IMPORTED")
