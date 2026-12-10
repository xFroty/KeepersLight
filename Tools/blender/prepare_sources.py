"""Cuts the downloaded CC0 originals down to the small files in Tools/blender/sources.

Only needed to remake those files; the normal art build just reads them.

    blender --background --factory-startup --disable-autoexec --python-exit-code 1 \
        --python Tools/blender/prepare_sources.py -- <human_base_meshes_bundle.blend> <Flare_Gun folder>

Where the two originals come from is written down in sources/SOURCES.md.
"""
import os
import shutil
import sys

import bpy
import numpy as np

BUNDLE, FLARE = (os.path.abspath(p) for p in sys.argv[sys.argv.index("--") + 1:][:2])
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "sources")
os.makedirs(OUT, exist_ok=True)


def hand():
    """The bundle's realistic right hand at its first level of detail, wrist at the origin.

    Axes: x towards the fingers, y towards the thumb, z out of the back of the hand.
    """
    bpy.ops.wm.read_factory_settings(use_empty=True)
    with bpy.data.libraries.load(BUNDLE, link=False) as (_, wanted):
        wanted.objects = ["Hand  - Realistic"]  # two spaces, as the bundle names it
    obj = wanted.objects[0]
    bpy.context.scene.collection.objects.link(obj)
    for modifier in obj.modifiers:
        modifier.levels = modifier.render_levels = modifier.total_levels
    bpy.context.view_layer.update()
    mesh = obj.evaluated_get(bpy.context.evaluated_depsgraph_get()).to_mesh()
    verts = np.array([(-v.co.z, v.co.x, -v.co.y) for v in mesh.vertices], dtype=np.float32) * 100.0  # cm
    faces = np.array([list(p.vertices) + [-1] * (4 - len(p.vertices)) for p in mesh.polygons], dtype=np.int32)
    # Face sets name the finger segments and the nails.
    sets = np.array([d.value for d in mesh.attributes[".sculpt_face_set"].data], dtype=np.int16)
    np.savez_compressed(os.path.join(OUT, "hand_realistic.npz"), verts=verts, faces=faces, sets=sets)
    print("hand", len(verts), "verts", len(faces), "faces")


def pixels(path, size):
    image = bpy.data.images.load(path)
    image.colorspace_settings.name = "Non-Color"
    image.scale(size, size)
    data = np.empty(size * size * 4, dtype=np.float32)
    image.pixels.foreach_get(data)
    return data.reshape(size, size, 4)


def save(name, data, file_format):
    size = data.shape[0]
    image = bpy.data.images.new(name, size, size, alpha=False)
    image.colorspace_settings.name = "Non-Color"
    image.pixels.foreach_set(data.astype(np.float32).ravel())
    image.file_format = file_format
    image.filepath_raw = os.path.join(OUT, name)
    image.save(quality=92)


def flare_gun():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    shutil.copyfile(os.path.join(FLARE, "FlareGun.fbx"), os.path.join(OUT, "flare_gun.fbx"))
    texture = lambda kind: os.path.join(FLARE, "FlareGun_%s.png" % kind)
    save("flare_gun_color.jpg", pixels(texture("Base_Color"), 1024), "JPEG")
    save("flare_gun_normal.png", pixels(texture("Normal_DirectX"), 1024), "PNG")
    # Packed the way glTF and the scanned models do it: green roughness, blue metal.
    packed = np.ones((1024, 1024, 4), dtype=np.float32)
    packed[..., 1] = pixels(texture("Roughness"), 1024)[..., 0]
    packed[..., 2] = pixels(texture("Metallic"), 1024)[..., 0]
    save("flare_gun_rough_metal.png", packed, "PNG")


hand()
flare_gun()
print("SOURCES READY")
