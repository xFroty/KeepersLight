"""Models the island, the lighthouse and the other original pieces.

    blender --background --python Tools/blender/build_models.py -- <output folder>

Everything is exported as .glb. Material slot names are what the Unreal import
script matches its materials against.
"""
import math
import os
import random
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector, noise as mnoise

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
import island_shape  # noqa: E402

OUT = os.path.abspath(sys.argv[sys.argv.index("--") + 1])
os.makedirs(OUT, exist_ok=True)


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def material(name):
    return bpy.data.materials.get(name) or bpy.data.materials.new(name)


def new_object(name, bm, mat_name, smooth=False):
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()
    mesh.materials.append(material(mat_name))
    for polygon in mesh.polygons:
        polygon.use_smooth = smooth
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    return obj


def box_uv(obj, metres_per_tile=2.0):
    """Projects UVs along each face's main axis so textures keep their real size."""
    mesh = obj.data
    layer = mesh.uv_layers.active or mesh.uv_layers.new(name="UVMap")
    for polygon in mesh.polygons:
        normal = polygon.normal
        axis = max(range(3), key=lambda i: abs(normal[i]))
        u, v = [i for i in range(3) if i != axis]
        for loop in polygon.loop_indices:
            co = mesh.vertices[mesh.loops[loop].vertex_index].co
            layer.data[loop].uv = (co[u] / metres_per_tile, co[v] / metres_per_tile)


def ring_solid(name, mat_name, rings, sides, caps=True, metres_per_tile=2.0, smooth=True):
    """A solid of revolution from (radius, height) rings, with cylindrical UVs."""
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    loops = []
    for radius, z in rings:
        loops.append([bm.verts.new((radius * math.cos(i / sides * math.tau),
                                    radius * math.sin(i / sides * math.tau), z)) for i in range(sides)])
    girth = math.tau * max(r for r, _ in rings)
    repeat = max(1, round(girth / metres_per_tile))
    for k in range(len(rings) - 1):
        for i in range(sides):
            j = (i + 1) % sides
            face = bm.faces.new((loops[k][i], loops[k][j], loops[k + 1][j], loops[k + 1][i]))
            face.smooth = smooth
            u0, u1 = i / sides * repeat, (i + 1) / sides * repeat
            v0, v1 = rings[k][1] / metres_per_tile, rings[k + 1][1] / metres_per_tile
            for loop, coord in zip(face.loops, ((u0, v0), (u1, v0), (u1, v1), (u0, v1))):
                loop[uv].uv = coord
    if caps:
        for ring, flip in ((loops[0], True), (loops[-1], False)):
            face = bm.faces.new(list(reversed(ring)) if flip else ring)
            for loop in face.loops:
                loop[uv].uv = (loop.vert.co.x / metres_per_tile, loop.vert.co.y / metres_per_tile)
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()
    mesh.materials.append(material(mat_name))
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    return obj


def block(name, mat_name, size, location, rotation_z=0.0, bevel=0.02):
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    bmesh.ops.scale(bm, vec=Vector(size), verts=bm.verts)
    if bevel > 0:
        bmesh.ops.bevel(bm, geom=list(bm.edges), offset=min(bevel, min(size) * 0.3),
                        segments=2, affect="EDGES", profile=0.5)
    bmesh.ops.rotate(bm, matrix=Matrix.Rotation(rotation_z, 3, "Z"), verts=bm.verts)
    bmesh.ops.translate(bm, vec=Vector(location), verts=bm.verts)
    obj = new_object(name, bm, mat_name)
    box_uv(obj)
    return obj


def rod(name, mat_name, start, end, radius, sides=8):
    start, end = Vector(start), Vector(end)
    direction = end - start
    obj = ring_solid(name, mat_name, [(radius, 0.0), (radius, direction.length)], sides)
    rotation = Vector((0, 0, 1)).rotation_difference(direction.normalized()).to_matrix().to_4x4()
    obj.data.transform(Matrix.Translation(start) @ rotation)
    return obj


def join(name, objects):
    bpy.ops.object.select_all(action="DESELECT")
    for obj in objects:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = objects[0]
    if len(objects) > 1:
        bpy.ops.object.join()
    result = bpy.context.view_layer.objects.active
    result.name = name
    result.data.name = name
    return result


def export(name, objects, **extra):
    bpy.ops.object.select_all(action="DESELECT")
    for obj in objects:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = objects[0]
    bpy.ops.export_scene.gltf(filepath=os.path.join(OUT, name + ".glb"), export_format="GLB",
                              use_selection=True, export_apply=True, **extra)
    print("EXPORTED", name)


# --------------------------------------------------------------------------
def island():
    reset()
    half, cells = 62.0, 200
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    grid = []
    for j in range(cells + 1):
        row = []
        for i in range(cells + 1):
            x = -half + 2 * half * i / cells
            y = -half + 2 * half * j / cells
            # Unreal's Y runs opposite to Blender's after the glTF import.
            z = island_shape.height(x * 100.0, -y * 100.0) / 100.0
            row.append(bm.verts.new((x, y, z)))
        grid.append(row)
    for j in range(cells):
        for i in range(cells):
            face = bm.faces.new((grid[j][i], grid[j][i + 1], grid[j + 1][i + 1], grid[j + 1][i]))
            face.smooth = True
            for loop in face.loops:
                loop[uv].uv = (loop.vert.co.x / 4.0, loop.vert.co.y / 4.0)
    bm.normal_update()
    export("SM_Island", [new_object("SM_Island", bm, "Terrain", smooth=True)])


def sea():
    reset()
    cells, reach = 380, 2500.0

    def spread(t):
        # Fine cells around the island, huge ones toward the horizon.
        u = t * 2 - 1
        return math.copysign(abs(u) ** 2.2, u) * reach

    bm = bmesh.new()
    grid = [[bm.verts.new((spread(i / cells), spread(j / cells), 0.0)) for i in range(cells + 1)]
            for j in range(cells + 1)]
    for j in range(cells):
        for i in range(cells):
            bm.faces.new((grid[j][i], grid[j][i + 1], grid[j + 1][i + 1], grid[j + 1][i]))
    export("SM_Sea", [new_object("SM_Sea", bm, "Water", smooth=True)])


def lighthouse():
    reset()
    parts = []
    parts.append(ring_solid("base", "Stone", [(3.35, -0.4), (3.25, 0.9), (3.05, 1.05)], 12, smooth=False))
    # Shaft: white, with one red band, tapering upward.
    def radius_at(z):
        return 2.65 - (z - 1.0) / 15.4 * 0.8

    for name, mat, low, high in (("shaft_low", "Plaster", 1.0, 7.2), ("band", "PlasterRed", 7.2, 10.4),
                                 ("shaft_high", "Plaster", 10.4, 16.4)):
        parts.append(ring_solid(name, mat, [(radius_at(low), low), (radius_at(high), high)], 40, caps=False))

    # Door on the side that faces the landing (-X).
    face_x = -radius_at(2.2)
    parts.append(block("door", "Wood", (0.22, 1.15, 2.15), (face_x - 0.02, 0, 2.1)))
    for side in (-0.72, 0.72):
        parts.append(block("jamb", "Stone", (0.42, 0.26, 2.4), (face_x - 0.03, side, 2.2)))
    parts.append(block("lintel", "Stone", (0.5, 1.9, 0.34), (face_x - 0.03, 0, 3.52)))
    parts.append(block("step", "Stone", (1.1, 2.2, 0.28), (-3.55, 0, 0.55)))
    parts.append(block("knob", "Metal", (0.08, 0.08, 0.08), (face_x - 0.17, 0.38, 2.05)))

    # Small deep windows winding up the tower.
    for angle, z in ((math.radians(150), 5.4), (math.radians(250), 9.0), (math.radians(110), 12.6)):
        r = radius_at(z)
        centre = Vector((math.cos(angle) * r, math.sin(angle) * r, z))
        parts.append(block("frame", "Stone", (0.3, 0.82, 1.14), centre, angle))
        parts.append(block("glass", "Glass", (0.1, 0.52, 0.84), centre * 1.0 + Vector((math.cos(angle), math.sin(angle), 0)) * 0.13, angle, bevel=0))
        parts.append(block("bar", "Metal", (0.06, 0.04, 0.84), centre + Vector((math.cos(angle), math.sin(angle), 0)) * 0.18, angle, bevel=0))

    # Gallery with railing.
    parts.append(ring_solid("corbel", "Stone", [(1.9, 15.9), (2.6, 16.45)], 24, caps=False, smooth=False))
    parts.append(ring_solid("deck", "Metal", [(2.75, 16.45), (2.75, 16.68)], 24, smooth=False))
    posts = 24
    for i in range(posts):
        a, b = i / posts * math.tau, (i + 1) / posts * math.tau
        foot = (math.cos(a) * 2.62, math.sin(a) * 2.62, 16.68)
        top = (foot[0], foot[1], 17.75)
        parts.append(rod("post", "Metal", foot, top, 0.028, 6))
        for z in (17.75, 17.25):
            parts.append(rod("rail", "Metal", (foot[0], foot[1], z),
                             (math.cos(b) * 2.62, math.sin(b) * 2.62, z), 0.03, 6))

    # Lantern room: a low wall, iron mullions and a red roof.
    parts.append(ring_solid("curb", "Metal", [(1.62, 16.68), (1.62, 17.25)], 10, smooth=False))
    for i in range(10):
        a, b = i / 10 * math.tau, (i + 1) / 10 * math.tau
        low = (math.cos(a) * 1.55, math.sin(a) * 1.55, 17.25)
        high = (low[0], low[1], 19.15)
        parts.append(rod("mullion", "Metal", low, high, 0.045, 6))
        parts.append(rod("transom", "Metal", (low[0], low[1], 18.2),
                         (math.cos(b) * 1.55, math.sin(b) * 1.55, 18.2), 0.025, 6))
    parts.append(ring_solid("eave", "RoofMetal", [(1.9, 19.1), (1.95, 19.28)], 20, smooth=False))
    parts.append(ring_solid("roof", "RoofMetal", [(1.9, 19.28), (1.35, 19.95), (0.55, 20.4), (0.22, 20.55)], 20))
    parts.append(ring_solid("vent", "Metal", [(0.28, 20.5), (0.28, 20.9), (0.12, 21.05)], 12))
    parts.append(rod("spike", "Metal", (0, 0, 21.0), (0, 0, 21.9), 0.035, 6))

    export("SM_Lighthouse", [join("SM_Lighthouse", parts)])

    reset()
    lens = ring_solid("SM_Lens", "Lens", [(0.28, 17.45), (0.55, 17.8), (0.62, 18.2), (0.55, 18.6), (0.28, 18.95)], 16)
    export("SM_Lens", [lens])


def flames():
    """Crossed upright cards; the material draws the fire on them."""
    reset()
    random.seed(3)
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    for k in range(6):
        angle = k / 6 * math.pi + random.uniform(-0.1, 0.1)
        width, tall = random.uniform(0.34, 0.5), random.uniform(0.55, 0.85)
        shift = Vector((random.uniform(-0.07, 0.07), random.uniform(-0.07, 0.07), 0))
        side = Vector((math.cos(angle), math.sin(angle), 0)) * width / 2
        corners = [shift - side, shift + side, shift + side + Vector((0, 0, tall)), shift - side + Vector((0, 0, tall))]
        face = bm.faces.new([bm.verts.new(c) for c in corners])
        for loop, coord in zip(face.loops, ((0, 0), (1, 0), (1, 1), (0, 1))):
            loop[uv].uv = coord
    export("SM_Flames", [new_object("SM_Flames", bm, "Flame")])


def rain():
    """A box of thin streaks. UV1.x holds each streak's height in the box (0..1)."""
    reset()
    random.seed(11)
    count, half, tall = 15000, 14.0, 16.0
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    data = bm.loops.layers.uv.new("Data")
    for _ in range(count):
        x, y = random.uniform(-half, half), random.uniform(-half, half)
        level = random.random()
        z = (level - 0.5) * tall
        angle = random.uniform(0, math.pi)
        side = Vector((math.cos(angle), math.sin(angle), 0)) * 0.0032
        length = random.uniform(0.16, 0.34)
        origin = Vector((x, y, z))
        corners = [origin - side, origin + side, origin + side + Vector((0, 0, length)), origin - side + Vector((0, 0, length))]
        face = bm.faces.new([bm.verts.new(c) for c in corners])
        for loop, coord in zip(face.loops, ((0, 0), (1, 0), (1, 1), (0, 1))):
            loop[uv].uv = coord
            loop[data].uv = (level, 0.0)
    export("SM_Rain", [new_object("SM_Rain", bm, "Rain")])


def shed():
    """The roofless remains of the keeper's workshop, behind the generator."""
    reset()
    random.seed(5)
    parts = []
    for i in range(18):
        x = -2.6 + i * 0.3
        tall = random.uniform(1.6, 2.7)
        parts.append(block("back", "Planks", (0.27, 0.07, tall), (x, 0, tall / 2), random.uniform(-0.03, 0.03)))
    for i in range(9):
        y = -0.15 - i * 0.3
        tall = random.uniform(1.1, 2.4) * (1 - i * 0.05)
        parts.append(block("side", "Planks", (0.07, 0.27, tall), (-2.72, y, tall / 2)))
    for x in (-2.72, -0.1, 2.55):
        parts.append(block("stud", "Planks", (0.16, 0.16, 2.8), (x, 0.08, 1.4)))
    parts.append(block("beam", "Planks", (5.4, 0.14, 0.16), (-0.05, 0.08, 2.35)))
    # A fallen sheet of the corrugated roof.
    sheet = bmesh.new()
    columns = 40
    rows = [[sheet.verts.new((i / columns * 2.4, y, math.sin(i / columns * math.tau * 12) * 0.025))
             for i in range(columns + 1)] for y in (0.0, 1.5)]
    for i in range(columns):
        sheet.faces.new((rows[0][i], rows[0][i + 1], rows[1][i + 1], rows[1][i]))
    sheet.transform(Matrix.Translation((0.4, -1.5, 0.28)) @ Matrix.Rotation(math.radians(-9), 4, "Y"))
    roof = new_object("sheet", sheet, "RoofMetal")
    box_uv(roof)
    parts.append(roof)
    export("SM_Shed", [join("SM_Shed", parts)])


def mast():
    """The floodlight mast beside the generator."""
    reset()
    parts = [rod("pole", "Metal", (0, 0, 0), (0, 0, 3.9), 0.07, 10),
             block("foot", "Stone", (0.55, 0.55, 0.3), (0, 0, 0.1)),
             block("arm", "Metal", (0.08, 0.7, 0.08), (0, 0, 3.85)),
             block("head_a", "Metal", (0.3, 0.26, 0.2), (0, -0.4, 3.95)),
             block("head_b", "Metal", (0.3, 0.26, 0.2), (0, 0.4, 3.95)),
             rod("brace", "Metal", (0, 0.35, 3.8), (0, 0, 3.3), 0.025, 6),
             rod("brace2", "Metal", (0, -0.35, 3.8), (0, 0, 3.3), 0.025, 6)]
    export("SM_Mast", [join("SM_Mast", parts)])


island()
sea()
lighthouse()
flames()
rain()
shed()
mast()
print("MODELS DONE")
