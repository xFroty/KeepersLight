"""Imports the wreck's models and builds her materials, all under Art/Wreck.

Run it through Tools/build_wreck.ps1, which models the source files first and clears
that folder. It creates nothing anywhere else; it only reads the textures, the weather
values and the plain surface material that Tools/import_art.py made.
"""
import os
import sys

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import materials  # noqa: E402
import wreck_shape  # noqa: E402

PROJECT = os.path.abspath(unreal.Paths.project_dir())
SOURCE = os.path.join(PROJECT, "Saved", "ArtSource", "wreck")

ART = "/Game/KeepersLight/Art"
WRECK = ART + "/Wreck"

MESHES = ("SM_WreckHull", "SM_WreckRigging", "SM_WreckChest", "SM_WreckChestLid", "SM_WreckReef", "SM_WreckBar")
# What the keeper and the drowned can bump into or stand on.
SOLID = ("SM_WreckHull", "SM_WreckChest", "SM_WreckReef", "SM_WreckBar")

P = unreal.MaterialProperty
tools = unreal.AssetToolsHelpers.get_asset_tools()
library = unreal.EditorAssetLibrary
registry = unreal.AssetRegistryHelpers.get_asset_registry()


def load(path):
    asset = library.load_asset(path)
    if asset is None:
        raise RuntimeError("Missing %s; run Tools/rebuild_art.ps1 first" % path)
    return asset


def textures(asset, kind):
    return load("%s/Textures/%s_%s" % (ART, asset, kind))


def wet_ground(name, source, metres, tint, pools, weather):
    """Rock or sand the sea has just left: dark, shining, with a line of foam where the water is.

    Mapped from the world, from above and from both sides. The game keeps SeaZ at the
    height of the water.
    """
    g = materials.Graph(WRECK, name, tangent_space_normal=False)
    position = g.world_position()
    normal = g.node(unreal.MaterialExpressionVertexNormalWS)
    # Bent by slow noise, so that the texture's repeat does not show as a grid.
    uvs = [g.custom(materials.NOISE + "return %s / %.1f + float2(N.n(%s / 270), N.n(%s / 270 + 7.7)) * 0.45;"
                    % (plane, metres * 100, plane, plane), 2, P=position) for plane in ("P.xy", "P.xz", "P.yz")]
    layers = {kind: [g.sample(textures(source, kind), kind, uv) for uv in uvs] for kind in ("Diffuse", "nor_dx", "Rough")}
    weights = g.custom("float3 W = pow(abs(N), 4); return W / (W.x + W.y + W.z);", 3, N=normal)

    def mixed(kind, output, size):
        return g.custom("return Top * W.z + Front * W.y + Side * W.x;", size, W=weights,
                        Top=(layers[kind][0], output), Front=(layers[kind][1], output), Side=(layers[kind][2], output))

    colour = mixed("Diffuse", "RGB", 3)
    rough = mixed("Rough", "R", 1)
    bumps = mixed("nor_dx", "RGB", 3)
    sea = g.scalar("SeaZ", wreck_shape.SEA_EBB)
    time = g.node(unreal.MaterialExpressionTime)

    pool = g.custom(materials.NOISE + """
float Hollow = N.n(P.xy / 190 + 5.7) * 0.65 + N.n(P.xy / 63) * 0.35;
return saturate((Hollow - (1 - Pools)) * 9) * saturate((Normal.z - 0.96) * 40);
""", 1, P=position, Normal=normal, Pools=g.constant(pools))
    foam = g.custom(materials.NOISE + """
float Wash = sin(Time * 0.9 + P.x * 0.011 + P.y * 0.017) * 13 + (N.n(P.xy / 140 + Time * 0.22) - 0.5) * 34;
float Over = P.z - (SeaZ + 6 + Wash);
float Edge = saturate(1 - abs(Over) / (12 + N.n(P.xy / 75 - Time * 0.1) * 26));
float Lace = smoothstep(0.35, 0.75, N.n(P.xy / 17 + Time * 0.35)) * 0.6 + smoothstep(0.4, 0.8, N.n(P.xy / 6 - Time * 0.5)) * 0.4;
return saturate(Edge * (0.2 + Lace * 1.2) - 0.1);
""", 1, P=position, Time=time, SeaZ=sea)

    g.to(g.custom(materials.NOISE + """
float Macro = lerp(0.6, 1.3, N.n(P.xy / 310) * 0.6 + N.n(P.xy / 87) * 0.4);
float Lapped = saturate((SeaZ + 55 - P.z) / 30);
float3 Land = C * Tint * Macro * lerp(1.0, 0.65, Lapped) * lerp(1.0, 0.45, Pool);
return lerp(Land, float3(0.2, 0.23, 0.25), Foam);
""", 3, P=position, C=colour, Tint=g.vector("Tint", tint), Pool=pool, Foam=foam, SeaZ=sea), P.MP_BASE_COLOR)
    g.to(g.custom("return lerp(lerp(max(R * 0.5, 0.2), 0.03, Pool), 0.8, Foam);", 1, R=rough, Pool=pool, Foam=foam),
         P.MP_ROUGHNESS)
    g.to(g.custom(materials.NOISE + materials.RIPPLES + """
float3 Rough = normalize(float3(Normal.xy + Map.xy * 0.9 * saturate(Normal.z), Normal.z));
float3 Still = normalize(float3(Rings.s(P.xy, Time) * 0.3 * saturate(Rain * 1.5), 1));
return normalize(lerp(Rough, Still, Pool));
""", 3, Normal=normal, Map=bumps, P=position, Time=time, Rain=g.weather(weather, "Rain"), Pool=pool), P.MP_NORMAL)
    g.to(g.custom("return lerp(0.28, 0.45, Pool);", 1, Pool=pool), P.MP_SPECULAR)
    return g.finish()


def brass():
    g = materials.Graph(WRECK, "M_ChestBrass")
    local = g.node(unreal.MaterialExpressionLocalPosition)
    g.to(g.custom(materials.NOISE + """
float Tarnish = N.n((P.xy + P.z) / 3.0) * 0.6 + N.n((P.yx - P.z) / 0.9) * 0.4;
return lerp(float3(0.3, 0.19, 0.055), float3(0.045, 0.07, 0.05), saturate(Tarnish * 2.4 - 1.1));
""", 3, P=local), P.MP_BASE_COLOR)
    g.to(g.constant(0.85), P.MP_METALLIC)
    g.to(g.constant(0.34), P.MP_ROUGHNESS)
    return g.finish()


def build_materials():
    """The material for every slot name the Blender script uses."""
    weather = load(ART + "/Materials/MPC_Weather")
    plain = load(ART + "/Materials/M_PBR")

    def made(name, source, tint, **scalars):
        return materials.instance(WRECK, "MI_" + name, plain, textures, source, tint, **scalars)

    def cloth(name, colour, roughness, grain, bump):
        return materials.worn(WRECK, "M_" + name, colour, roughness, grain, bump)

    return {
        "WreckWood": made("WreckWood", "weathered_planks", (0.72, 0.68, 0.62), RoughScale=0.62),
        "WreckIron": made("WreckIron", "rusty_painted_metal", (0.13, 0.07, 0.045), Metallic=0.45, RoughScale=0.85),
        "WreckSail": cloth("WreckSail", (0.052, 0.048, 0.036), 0.7, 0.8, 0.5),
        "WreckRope": cloth("WreckRope", (0.032, 0.025, 0.015), 0.65, 0.3, 0.6),
        "WreckWeed": cloth("WreckWeed", (0.007, 0.015, 0.003), 0.24, 0.5, 0.3),
        "WreckShell": cloth("WreckShell", (0.055, 0.05, 0.038), 0.45, 0.4, 0.6),
        "ChestWood": made("ChestWood", "weathered_planks", (1.15, 0.82, 0.55), RoughScale=0.55),
        "ChestIron": made("ChestIron", "rusty_painted_metal", (0.07, 0.07, 0.08), Metallic=0.6, RoughScale=0.7),
        "ChestBrass": brass(),
        "ChestShell": cloth("ChestShell", (0.11, 0.008, 0.005), 0.4, 0.4, 0.2),
        "WreckReef": wet_ground("M_WreckReef", "mossy_rock", 2.4, (0.34, 0.36, 0.33), 0.34, weather),
        "WreckSand": wet_ground("M_WreckSand", "coast_sand_rocks_02", 3.0, (0.6, 0.57, 0.53), 0.3, weather),
    }


def import_file(path, destination):
    if not os.path.exists(path):
        raise RuntimeError("Missing " + path)
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", path)
    task.set_editor_property("destination_path", destination)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", True)
    tools.import_asset_tasks([task])


def import_mesh(name, built):
    staging = WRECK + "/Staging/" + name
    import_file(os.path.join(SOURCE, name + ".glb"), staging)
    registry.scan_paths_synchronous([staging], True)
    meshes = [str(data.package_name) for data in registry.get_assets_by_path(staging, recursive=True)
              if str(data.asset_class_path.asset_name) == "StaticMesh"]
    if len(meshes) != 1:
        raise RuntimeError("%s imported as %s" % (name, meshes))
    target = WRECK + "/" + name
    if not library.rename_asset(meshes[0], target):
        raise RuntimeError("Could not move %s to %s" % (meshes[0], target))
    mesh = load(target)
    for index, slot in enumerate(mesh.get_editor_property("static_materials")):
        wanted = str(slot.get_editor_property("material_slot_name"))
        if wanted not in built:
            raise RuntimeError("%s has no material for slot %s" % (name, wanted))
        mesh.set_material(index, built[wanted])
    nanite = mesh.get_editor_property("nanite_settings")
    nanite.enabled = False
    mesh.set_editor_property("nanite_settings", nanite)
    if name in SOLID:
        body = mesh.get_editor_property("body_setup")
        body.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    library.save_loaded_asset(mesh)
    library.delete_directory(staging)
    box = mesh.get_bounding_box()
    unreal.log("KEEPER_WRECK %s %s %s" % (name, box.min, box.max))


def main():
    if library.does_directory_exist(WRECK):
        raise RuntimeError(WRECK + " is still there; run Tools/build_wreck.ps1")
    built = build_materials()
    for name in MESHES:
        import_mesh(name, built)
    library.delete_directory(WRECK + "/Staging")
    unreal.log("KEEPER_WRECK_IMPORTED")


main()
