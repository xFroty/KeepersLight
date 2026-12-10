"""Imports the art into the project and builds its materials.

Run it through Tools/rebuild_art.ps1, which fetches and models the source files
first and clears the generated folders this script cannot safely overwrite.
"""
import json
import os
import sys

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import fetch_assets  # noqa: E402
import island_shape  # noqa: E402
import materials  # noqa: E402

PROJECT = os.path.abspath(unreal.Paths.project_dir())
SOURCE = os.path.join(PROJECT, "Saved", "ArtSource")

ART = "/Game/KeepersLight/Art"
MESHES = ART + "/Meshes"
SCANS = ART + "/Scans"
CREATURE = ART + "/Creature"
TEXTURES = ART + "/Textures"

# Our own Blender pieces. The torch is imported later: it wears a scan's materials.
MODELLED = ("SM_Island", "SM_Sea", "SM_Lighthouse", "SM_Lens", "SM_Flames", "SM_Rain", "SM_Shed", "SM_Mast",
            "SM_Hand", "SM_Steamer", "SM_FuseBox", "SM_FlareGun")

# Scans dense enough to be worth Nanite. Grass stays out: it is masked and tiny.
NO_NANITE = ("grass_medium_01", "grass_medium_02")

tools = unreal.AssetToolsHelpers.get_asset_tools()
library = unreal.EditorAssetLibrary
registry = unreal.AssetRegistryHelpers.get_asset_registry()


def import_file(path, destination):
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", path)
    task.set_editor_property("destination_path", destination)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", True)
    tools.import_asset_tasks([task])


def assets_in(folder, class_name=None):
    registry.scan_paths_synchronous([folder], True)
    found = []
    for data in registry.get_assets_by_path(folder, recursive=True):
        kind = str(data.asset_class_path.asset_name)
        if class_name is None or kind == class_name:
            found.append(str(data.package_name))
    return sorted(found)


def set_nanite(mesh, enabled):
    settings = mesh.get_editor_property("nanite_settings")
    if settings.enabled == enabled:
        return
    settings.enabled = enabled
    mesh.set_editor_property("nanite_settings", settings)


def collide_with_triangles(mesh):
    body = mesh.get_editor_property("body_setup")
    body.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)


def bounds_of(mesh):
    box = mesh.get_bounding_box()
    return [round(v, 1) for v in (box.min.x, box.min.y, box.min.z, box.max.x, box.max.y, box.max.z)]


def import_textures():
    for asset in fetch_assets.TEXTURES:
        for kind in fetch_assets.TEXTURE_MAPS:
            name = "%s_%s" % (asset, kind)
            if library.does_asset_exist(TEXTURES + "/" + name):
                continue
            import_file(os.path.join(SOURCE, "polyhaven", "textures", asset, name + ".jpg"), TEXTURES)
            texture = library.load_asset(TEXTURES + "/" + name)
            if kind == "nor_dx":
                texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
                texture.set_editor_property("srgb", False)
            elif kind == "Rough":
                texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
                texture.set_editor_property("srgb", False)
            library.save_loaded_asset(texture)

    # The flare pistol's maps are kept beside the script that models it.
    compression = unreal.TextureCompressionSettings
    for name, kind, srgb in (("flare_gun_color.jpg", compression.TC_DEFAULT, True),
                             ("flare_gun_normal.png", compression.TC_NORMALMAP, False),
                             ("flare_gun_rough_metal.png", compression.TC_MASKS, False)):
        path = TEXTURES + "/" + os.path.splitext(name)[0]
        if not library.does_asset_exist(path):
            import_file(os.path.join(HERE, "blender", "sources", name), TEXTURES)
        own_texture(library.load_asset(path), srgb, kind)


def import_scans(report):
    for asset in fetch_assets.MODELS:
        folder = SCANS + "/" + asset
        fresh = not assets_in(folder, "StaticMesh")
        if fresh:
            import_file(os.path.join(SOURCE, "polyhaven", "models", asset, asset + ".gltf"), folder)
        meshes = assets_in(folder, "StaticMesh")
        if not meshes:
            raise RuntimeError("Nothing imported for " + asset)
        report[asset] = {}
        for path in meshes:
            mesh = library.load_asset(path)
            if fresh:
                set_nanite(mesh, asset not in NO_NANITE)
                collide_with_triangles(mesh)
                library.save_loaded_asset(mesh)
            report[asset][path] = bounds_of(mesh)


def own_texture(source, srgb, compression):
    if source.get_editor_property("srgb") != srgb or source.get_editor_property("compression_settings") != compression:
        source.set_editor_property("compression_settings", compression)
        source.set_editor_property("srgb", srgb)
        library.save_loaded_asset(source)
    return source


def scan_instance(imported, folder, master):
    """Our own instance with the textures the importer wired into its material."""
    editing = unreal.MaterialEditingLibrary
    name = "MI_" + imported.get_name()
    path = folder + "/" + name
    instance = tools.create_asset(name, folder, unreal.MaterialInstanceConstant,
                                  unreal.MaterialInstanceConstantFactoryNew())
    editing.set_material_instance_parent(instance, master)
    compression = unreal.TextureCompressionSettings
    for source, target, srgb, kind in (("BaseColorTexture", "BaseColor", True, compression.TC_DEFAULT),
                                       ("NormalTexture", "Normal", False, compression.TC_NORMALMAP),
                                       ("MetallicRoughnessTexture", "MetalRough", False, compression.TC_MASKS)):
        texture = editing.get_material_instance_texture_parameter_value(imported, source)
        editing.set_material_instance_texture_parameter_value(instance, target, own_texture(texture, srgb, kind))
    for factor in ("MetallicFactor", "RoughnessFactor"):
        editing.set_material_instance_scalar_parameter_value(
            instance, factor, editing.get_material_instance_scalar_parameter_value(imported, factor))
    editing.update_material_instance(instance)
    library.save_asset(path, only_if_is_dirty=False)
    return instance


def finish_scan_materials(built):
    """Moves every scan onto materials of ours: the importer's cannot be shipped with Nanite meshes."""
    textures = lambda asset, kind: library.load_asset("%s/%s_%s" % (TEXTURES, asset, kind))
    folder_materials = ART + "/Materials"
    weather = materials.weather_collection(folder_materials)
    master = materials.scan_master(folder_materials, textures, weather)

    for asset in fetch_assets.MODELS:
        folder = SCANS + "/" + asset
        meshes = [library.load_asset(path) for path in assets_in(folder, "StaticMesh")]
        if asset.startswith("grass_"):
            images = assets_in(folder, "Texture2D")
            material = materials.foliage(
                folder_materials, "M_" + asset,
                library.load_asset(next(t for t in images if "_diff" in t)),
                library.load_asset(next(t for t in images if "_nor" in t)), weather)
            for mesh in meshes:
                mesh.set_material(0, material)
                library.save_loaded_asset(mesh)
            for path in assets_in(folder, "MaterialInstanceConstant"):
                library.delete_asset(path)
            continue

        made = {}
        for mesh in meshes:
            changed = False
            for index, slot in enumerate(mesh.get_editor_property("static_materials")):
                current = slot.get_editor_property("material_interface")
                if "glass" in str(slot.get_editor_property("material_slot_name")).lower():
                    mesh.set_material(index, built["Glass"])
                    changed = True
                    continue
                if current is None:
                    raise RuntimeError("%s lost its material; delete %s and run again" % (mesh.get_name(), folder))
                if current.get_name().startswith("MI_"):
                    # Made on an earlier run: only the master has been rebuilt since.
                    unreal.MaterialEditingLibrary.set_material_instance_parent(current, master)
                    library.save_loaded_asset(current)
                elif current.get_path_name().startswith(SCANS):
                    if current.get_name() not in made:
                        made[current.get_name()] = scan_instance(current, folder, master)
                    mesh.set_material(index, made[current.get_name()])
                    changed = True
            if changed:
                library.save_loaded_asset(mesh)
        for path in assets_in(folder, "MaterialInstanceConstant"):
            if not path.rsplit("/", 1)[-1].startswith("MI_"):
                library.delete_asset(path)


def move_to(path, target):
    if path != target:
        if library.does_asset_exist(target):
            library.delete_asset(target)
        if not library.rename_asset(path, target):
            raise RuntimeError("Could not move %s to %s" % (path, target))


def import_models(built, report, names=MODELLED):
    """The pieces that come out of our own Blender scripts."""
    for name in names:
        staging = ART + "/Staging/" + name
        import_file(os.path.join(SOURCE, "models", name + ".glb"), staging)
        meshes = assets_in(staging, "StaticMesh")
        if len(meshes) != 1:
            raise RuntimeError("%s imported as %s" % (name, meshes))
        target = MESHES + "/" + name
        move_to(meshes[0], target)
        mesh = library.load_asset(target)

        slots = mesh.get_editor_property("static_materials")
        for index, slot in enumerate(slots):
            wanted = str(slot.get_editor_property("material_slot_name"))
            if wanted not in built:
                raise RuntimeError("%s has no material for slot %s" % (name, wanted))
            mesh.set_material(index, built[wanted])

        set_nanite(mesh, name in ("SM_Lighthouse", "SM_Shed", "SM_Mast"))
        if name in ("SM_Island", "SM_Lighthouse", "SM_Shed", "SM_Mast", "SM_FuseBox"):
            collide_with_triangles(mesh)
        library.save_loaded_asset(mesh)
        library.delete_directory(staging)
        report[name] = bounds_of(mesh)


def import_torch(report):
    """The torch as the fist holds it: the scan without its wrist cord, in the scan's own materials."""
    scanned = {}
    for path in assets_in(SCANS + "/small_plastic_torch", "StaticMesh"):
        for slot in library.load_asset(path).get_editor_property("static_materials"):
            name = str(slot.get_editor_property("material_slot_name"))
            scanned[name] = slot.get_editor_property("material_interface")
    import_models(scanned, report, ("SM_Torch",))


def import_creature(built, report):
    staging = ART + "/Staging/Drowned"
    import_file(os.path.join(SOURCE, "models", "SK_Drowned.glb"), staging)

    skeletal = assets_in(staging, "SkeletalMesh")
    skeletons = assets_in(staging, "Skeleton")
    animations = assets_in(staging, "AnimSequence")
    unreal.log("KEEPER_CREATURE %s %s %s" % (skeletal, skeletons, animations))
    if len(skeletal) != 1 or len(skeletons) != 1:
        raise RuntimeError("Unexpected creature import: %s %s" % (skeletal, skeletons))

    move_to(skeletons[0], CREATURE + "/SKEL_Drowned")
    move_to(skeletal[0], CREATURE + "/SK_Drowned")
    for clip in ("Idle", "Walk", "Attack"):
        matches = [a for a in animations if clip.lower() in a.rsplit("/", 1)[-1].lower()]
        if len(matches) != 1:
            raise RuntimeError("No single %s animation in %s" % (clip, animations))
        move_to(matches[0], CREATURE + "/A_Drowned_" + clip)

    mesh = library.load_asset(CREATURE + "/SK_Drowned")
    slots = mesh.get_editor_property("materials")
    replaced = []
    for slot in slots:
        wanted = str(slot.get_editor_property("material_slot_name"))
        slot.set_editor_property("material_interface", built[wanted])
        replaced.append(slot)
    mesh.set_editor_property("materials", replaced)
    library.save_loaded_asset(mesh)
    for clip in ("Idle", "Walk", "Attack"):
        library.save_asset(CREATURE + "/A_Drowned_" + clip, only_if_is_dirty=False)
    library.save_asset(CREATURE + "/SKEL_Drowned", only_if_is_dirty=False)
    library.delete_directory(staging)
    bounds = mesh.get_bounds()
    report["SK_Drowned"] = {"origin": [bounds.origin.x, bounds.origin.y, bounds.origin.z],
                            "extent": [bounds.box_extent.x, bounds.box_extent.y, bounds.box_extent.z]}


def main():
    if library.does_directory_exist(MESHES) or library.does_directory_exist(CREATURE):
        raise RuntimeError("Generated art is still there; run Tools/rebuild_art.ps1")
    report = {}
    import_textures()
    built = materials.build(ART + "/Materials", TEXTURES, island_shape)
    import_models(built, report)
    import_creature(built, report)
    import_scans(report)
    finish_scan_materials(built)
    import_torch(report)
    library.delete_directory(ART + "/Staging")
    with open(os.path.join(SOURCE, "import_report.json"), "w") as handle:
        json.dump(report, handle, indent=1)
    unreal.log("KEEPER_ART_IMPORTED")


main()
