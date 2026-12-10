"""Models the small boat that calls for help, and the sailor who waves from it.

    blender --background --python-exit-code 1 --python Tools/blender/build_vessels.py -- <output folder>

Everything is exported as .glb. Material slot names are what Tools/import_vessels.py
matches its materials against. The boat floats with its waterline at height 0 and
its bow toward +X. The sailor stands on his feet facing +X; his right arm is a piece
of its own, hung from the shoulder so the game can wave it.
"""
import math
import os
import sys

import bpy
from mathutils import Vector

OUT = os.path.abspath(sys.argv[sys.argv.index("--") + 1])
os.makedirs(OUT, exist_ok=True)


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def material(name):
    return bpy.data.materials.get(name) or bpy.data.materials.new(name)


def box_uv(obj, metres_per_tile=2.0):
    mesh = obj.data
    layer = mesh.uv_layers.active or mesh.uv_layers.new(name="UVMap")
    for polygon in mesh.polygons:
        axis = max(range(3), key=lambda i: abs(polygon.normal[i]))
        u, v = [i for i in range(3) if i != axis]
        for loop in polygon.loop_indices:
            co = mesh.vertices[mesh.loops[loop].vertex_index].co
            layer.data[loop].uv = (co[u] / metres_per_tile, co[v] / metres_per_tile)


def mesh_object(name, mat_name, verts, faces, smooth=False):
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata([tuple(v) for v in verts], [], [tuple(f) for f in faces])
    mesh.materials.append(material(mat_name))
    for polygon in mesh.polygons:
        polygon.use_smooth = smooth
    mesh.update()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    box_uv(obj)
    return obj


def tube(name, mat_name, points, radius, sides=8, smooth=True, squash=1.0):
    """A capped pipe along a polyline. `radius` is a number or one per point; `squash` flattens it in Y."""
    pts = [Vector(p) for p in points]
    radii = radius if isinstance(radius, (list, tuple)) else [radius] * len(pts)
    verts, faces = [], []
    normal = None
    for i, point in enumerate(pts):
        tangent = (pts[min(i + 1, len(pts) - 1)] - pts[max(i - 1, 0)]).normalized()
        if normal is None:
            upright = Vector((0, 0, 1)) if abs(tangent.z) < 0.9 else Vector((1, 0, 0))
        else:
            upright = normal
        normal = (upright - tangent * upright.dot(tangent)).normalized()
        binormal = tangent.cross(normal)
        for s in range(sides):
            a = s / sides * math.tau
            offset = (normal * math.cos(a) + binormal * math.sin(a)) * radii[i]
            offset.y *= squash
            verts.append(point + offset)
    for i in range(len(pts) - 1):
        for s in range(sides):
            j = (s + 1) % sides
            faces.append((i * sides + s, i * sides + j, (i + 1) * sides + j, (i + 1) * sides + s))
    faces.append(tuple(reversed(range(sides))))
    faces.append(tuple((len(pts) - 1) * sides + s for s in range(sides)))
    return mesh_object(name, mat_name, verts, faces, smooth)


def block(name, mat_name, size, centre):
    x, y, z = (s / 2 for s in size)
    c = Vector(centre)
    verts = [c + Vector((i * x, j * y, k * z)) for i in (-1, 1) for j in (-1, 1) for k in (-1, 1)]
    faces = [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)]
    return mesh_object(name, mat_name, verts, faces)


def strip(name, mat_name, first, second, outward, smooth=True):
    """Quads between two rows of points, wound to face `outward`."""
    verts = [Vector(p) for p in first] + [Vector(p) for p in second]
    n = len(first)
    faces = []
    for i in range(n - 1):
        unique = []
        for k in (i, i + 1, n + i + 1, n + i):
            if all((verts[k] - verts[j]).length > 1e-4 for j in unique):
                unique.append(k)
        if len(unique) < 3:
            continue
        a = verts[unique[0]]
        normal = Vector((0, 0, 0))
        for p, q in zip(unique[1:], unique[2:]):
            normal += (verts[p] - a).cross(verts[q] - a)
        if normal.dot(Vector(outward)) < 0:
            unique.reverse()
        faces.append(unique)
    return mesh_object(name, mat_name, verts, faces, smooth)


def export(name, parts):
    bpy.ops.object.select_all(action="DESELECT")
    for part in parts:
        part.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    bpy.ops.object.join()
    result = bpy.context.view_layer.objects.active
    result.name = result.data.name = name
    bpy.ops.export_scene.gltf(filepath=os.path.join(OUT, name + ".glb"), export_format="GLB",
                              use_selection=True, export_apply=True)
    print("EXPORTED", name)


# ---------------------------------------------------------------- the boat
STERN, STEM = -5.4, 5.6
DECK = 0.92
HALF_BEAM = 1.72


def sheer(x):
    """The top of the hull, rising to bow and stern."""
    return 1.08 + 0.72 * max(0.0, x / STEM) ** 2 + 0.3 * max(0.0, x / STERN) ** 2


def half_deck(x):
    t = (x - STERN) / (STEM - STERN)
    bow = max(0.0, (t - 0.52) / 0.48)
    return HALF_BEAM * (1.0 - bow ** 2.1) * (0.74 + 0.26 * min(1.0, t / 0.35))


def stations(count=36):
    return [STERN + (STEM - STERN) * i / count for i in range(count + 1)]


def boat():
    reset()
    parts = []
    xs = stations()
    # Keel, bilge, waterline, the red topsides and the white strake that takes the light.
    levels = [(0.08, lambda x: -0.85), (0.66, lambda x: -0.55), (0.93, lambda x: 0.0),
              (0.99, lambda x: sheer(x) - 0.2), (1.02, lambda x: sheer(x) + 0.26)]
    skins = ["ShipHull", "ShipHull", "ShipHull", "ShipWhite"]
    for side in (-1, 1):
        rows = [[(x, side * half_deck(x) * width, height(x)) for x in xs] for width, height in levels]
        for level, skin in enumerate(skins):
            parts.append(strip("hull", skin, rows[level], rows[level + 1], (0, side, -0.7 if level < 2 else 0.05)))
        # The inside of the bulwark, and the rail along its top.
        inner = [(x, side * max(0.0, half_deck(x) - 0.1), DECK) for x in xs]
        crest = [(x, side * max(0.0, half_deck(x) - 0.1), sheer(x) + 0.26) for x in xs]
        parts.append(strip("inner", "ShipDeck", inner, crest, (0, -side, 0)))
        parts.append(tube("rail", "Wood", [(x, side * half_deck(x) * 1.02, sheer(x) + 0.28) for x in xs], 0.07, 6))
        parts.append(tube("rubbing", "Wood", [(x, side * half_deck(x) * 1.01, sheer(x) - 0.2) for x in xs], 0.06, 4))
    parts.append(strip("deck", "ShipDeck", [(x, -half_deck(x), DECK) for x in xs],
                       [(x, half_deck(x), DECK) for x in xs], (0, 0, 1), smooth=False))
    # The flat of the stern.
    w = half_deck(STERN)
    for low, high, narrow, wide, skin in ((-0.85, 0.0, 0.08, 0.93, "ShipHull"), (0.0, sheer(STERN) - 0.2, 0.93, 0.99, "ShipHull"),
                                          (sheer(STERN) - 0.2, sheer(STERN) + 0.26, 0.99, 1.02, "ShipWhite")):
        parts.append(strip("transom", skin, [(STERN, -w * narrow, low), (STERN, w * narrow, low)],
                           [(STERN, -w * wide, high), (STERN, w * wide, high)], (-1, 0, 0), smooth=False))
    parts.append(tube("stem", "Wood", [(STEM - 0.35, 0, -0.5), (STEM - 0.02, 0, 0.4), (STEM + 0.12, 0, sheer(STEM) + 0.45)],
                      0.09, 6))

    # The wheelhouse, aft, with its windows lit.
    parts.append(block("house", "ShipWhite", (1.75, 1.7, 1.75), (-2.9, 0, DECK + 0.87)))
    parts.append(block("roof", "ShipHull", (2.05, 1.95, 0.12), (-2.85, 0, DECK + 1.81)))
    for y in (-0.42, 0.42):
        parts.append(block("front", "ShipLights", (0.02, 0.5, 0.36), (-2.01, y, DECK + 1.28)))
    for side in (-1, 1):
        parts.append(block("side", "ShipLights", (0.55, 0.02, 0.34), (-2.75, side * 0.86, DECK + 1.28)))
        ring = [(-3.4 + 0.3 * math.cos(i / 20 * math.tau), side * 0.9, DECK + 0.85 + 0.3 * math.sin(i / 20 * math.tau))
                for i in range(21)]
        parts.append(tube("lifering", "ShipHull", ring, 0.07, 6))
    parts.append(tube("funnel", "ShipHull", [(-3.45, 0.4, DECK + 1.8), (-3.45, 0.4, DECK + 2.7)], 0.13, 10))

    # The mast, with the sail furled on its boom.
    parts.append(tube("mast", "Wood", [(0.6, 0, DECK), (0.6, 0, 4.6), (0.6, 0, 7.35)], [0.11, 0.09, 0.045], 10))
    parts.append(tube("boom", "Wood", [(0.6, 0, 2.95), (-1.75, 0, 3.0)], 0.055, 8))
    parts.append(tube("furled", "ShipWhite", [(0.45, 0, 3.1), (-0.3, 0.02, 3.16), (-1.0, -0.02, 3.13), (-1.65, 0, 3.1)],
                      [0.1, 0.17, 0.15, 0.08], 10))
    parts.append(tube("yard", "Wood", [(0.6, -1.1, 5.4), (0.6, 1.1, 5.4)], 0.045, 6))
    for a, b in (((0.6, 0, 7.2), (STEM, 0, sheer(STEM) + 0.4)), ((0.6, 0, 7.2), (STERN + 0.1, 0, sheer(STERN) + 0.3)),
                 ((0.6, 0, 6.2), (0.0, -half_deck(0.0), sheer(0.0) + 0.3)),
                 ((0.6, 0, 6.2), (0.0, half_deck(0.0), sheer(0.0) + 0.3))):
        parts.append(tube("stay", "Metal", [a, b], 0.014, 3, smooth=False))
    # Posts for the bow and stern lamps.
    parts.append(tube("bowpost", "Metal", [(5.0, 0, DECK), (5.0, 0, 2.22)], 0.04, 6))
    parts.append(tube("sternpost", "Metal", [(-4.8, 0, DECK), (-4.8, 0, 2.22)], 0.04, 6))
    # Gear on deck.
    parts.append(block("hatch", "Wood", (1.2, 1.1, 0.28), (3.0, 0, DECK + 0.14)))
    for x, y in ((-0.7, 0.9), (-0.25, 1.0), (4.0, -0.35)):
        parts.append(tube("cask", "Wood", [(x, y, DECK), (x, y, DECK + 0.28), (x, y, DECK + 0.58)], [0.19, 0.24, 0.19], 12))
    export("SM_Boat", parts)


# ---------------------------------------------------------------- the sailor
def lump(name, mat_name, centre, radius, height, sides=14):
    """A rounded blob: head, hat or fist."""
    c = Vector(centre)
    points = [c + Vector((0, 0, height * k)) for k in (-0.5, -0.38, 0.0, 0.38, 0.5)]
    return tube(name, mat_name, points, [radius * k for k in (0.35, 0.78, 1.0, 0.78, 0.35)], sides)


def sailor():
    reset()
    parts = []
    for side in (-1, 1):
        parts.append(tube("boot", "Glove", [(0.05, side * 0.13, 0.0), (0.0, side * 0.12, 0.1), (0.0, side * 0.12, 0.46)],
                          [0.095, 0.085, 0.09], 10))
        parts.append(tube("leg", "SleeveTrim", [(0.0, side * 0.12, 0.44), (0.0, side * 0.1, 0.92)], [0.095, 0.11], 10))
    # A long oilskin coat and a sou'wester.
    parts.append(tube("coat", "Sleeve", [(0, 0, 0.72), (0, 0, 0.98), (0, 0, 1.25), (0, 0, 1.42), (0, 0, 1.5)],
                      [0.25, 0.2, 0.235, 0.22, 0.09], 16, squash=1.05))
    parts.append(tube("belt", "Glove", [(0, 0, 0.97), (0, 0, 1.03)], 0.207, 16, squash=1.05))
    parts.append(lump("head", "Wood", (0.015, 0, 1.62), 0.11, 0.25))
    parts.append(tube("brim", "Sleeve", [(-0.02, 0, 1.69), (-0.005, 0, 1.72)], [0.2, 0.15], 16))
    parts.append(lump("crown", "Sleeve", (0.0, 0, 1.745), 0.125, 0.12))
    # The left arm hangs on to something at the rail.
    parts.append(tube("arm", "Sleeve", [(0.0, 0.23, 1.38), (0.06, 0.32, 1.12), (0.24, 0.31, 0.98)], [0.085, 0.07, 0.055], 10))
    parts.append(lump("fist", "Glove", (0.28, 0.31, 0.97), 0.055, 0.1))
    parts.append(lump("shoulder", "Sleeve", (0.0, -0.22, 1.38), 0.09, 0.16))
    export("SM_Sailor", parts)


def sailor_arm():
    """From the shoulder straight up, a lantern held at the end."""
    reset()
    parts = [tube("arm", "Sleeve", [(0, 0, 0.0), (0.02, -0.02, 0.3), (0.0, 0.0, 0.58)], [0.09, 0.07, 0.058], 10),
             lump("fist", "Glove", (0, 0, 0.63), 0.058, 0.11),
             tube("handle", "Metal", [(-0.07, 0, 0.72), (-0.05, 0, 0.66), (0.05, 0, 0.66), (0.07, 0, 0.72)], 0.009, 5),
             tube("cap", "Metal", [(0, 0, 0.71), (0, 0, 0.745), (0, 0, 0.77)], [0.09, 0.085, 0.03], 12),
             tube("glass", "ShipLights", [(0, 0, 0.77), (0, 0, 0.9)], 0.062, 12),
             tube("foot", "Metal", [(0, 0, 0.9), (0, 0, 0.93)], 0.085, 12)]
    for i in range(4):
        a = (i + 0.5) / 4 * math.tau
        x, y = 0.078 * math.cos(a), 0.078 * math.sin(a)
        parts.append(tube("bar", "Metal", [(x, y, 0.74), (x, y, 0.92)], 0.008, 4))
    export("SM_SailorArm", parts)


boat()
sailor()
sailor_arm()
print("VESSELS DONE")
