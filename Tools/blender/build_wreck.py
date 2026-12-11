"""Models the wreck of the Constance: her broken hull and rigging, the sea chest, her reef
and the sandbar that low tide uncovers.

    blender --background --python-exit-code 1 --python Tools/blender/build_wreck.py -- <output folder>

Everything is exported as .glb. Material slot names are what Tools/import_wreck.py
matches its materials against.

All points here are written in Unreal centimetres and turned into Blender's on the way
out. The hull, mast and chest are in their own frames; the reef and sandbar are in the
frame Tools/wreck_shape.py describes.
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
import wreck_shape as wreck  # noqa: E402

OUT = os.path.abspath(sys.argv[sys.argv.index("--") + 1])
os.makedirs(OUT, exist_ok=True)

# A tile of the plank texture is two metres, with nine boards across it.
TILE = 200.0


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def material(name):
    return bpy.data.materials.get(name) or bpy.data.materials.new(name)


class Part:
    """One piece being built: points in Unreal centimetres, faces and their UVs."""

    def __init__(self):
        self.verts, self.faces, self.uvs = [], [], []

    def vert(self, point):
        self.verts.append(Vector(point))
        return len(self.verts) - 1

    def face(self, indices, uvs=None):
        self.faces.append(list(indices))
        self.uvs.append(uvs or [(self.verts[i].x / TILE + self.verts[i].z / TILE, self.verts[i].y / TILE)
                                for i in indices])

    def make(self, name, mat_name, smooth=False, solid=True, upward=False):
        mesh = bpy.data.meshes.new(name)
        # Unreal's Y runs opposite to Blender's after the glTF import.
        mesh.from_pydata([(v.x / 100.0, -v.y / 100.0, v.z / 100.0) for v in self.verts], [], self.faces)
        mesh.materials.append(material(mat_name))
        layer = mesh.uv_layers.new(name="UVMap")
        for polygon, uvs in zip(mesh.polygons, self.uvs):
            polygon.use_smooth = smooth
            for loop, uv in zip(polygon.loop_indices, uvs):
                layer.data[loop].uv = uv
        mesh.update()
        if solid or upward:
            bm = bmesh.new()
            bm.from_mesh(mesh)
            if solid:
                bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
            else:
                bm.normal_update()
                if sum(f.normal.z for f in bm.faces) < 0:
                    bmesh.ops.reverse_faces(bm, faces=bm.faces)
            bm.to_mesh(mesh)
            bm.free()
        obj = bpy.data.objects.new(name, mesh)
        bpy.context.collection.objects.link(obj)
        return obj


def sweep(name, mat_name, points, sections, smooth=False, column=0, caps=True):
    """A beam along a path. sections is one list of (point offsets) per path point."""
    part = Part()
    count = len(sections[0])
    along = 0.0
    previous = None
    rows, runs = [], []
    for point, section in zip(points, sections):
        point = Vector(point)
        if previous is not None:
            along += (point - previous).length
        previous = point
        rows.append([part.vert(point + Vector(offset)) for offset in section])
        runs.append(along)
    for i in range(len(rows) - 1):
        across = 0.0
        for s in range(count):
            j = (s + 1) % count
            width = (Vector(sections[i][j]) - Vector(sections[i][s])).length
            u0 = column / 9.0 + across / TILE
            u1 = column / 9.0 + (across + width) / TILE
            across += width
            part.face((rows[i][s], rows[i][j], rows[i + 1][j], rows[i + 1][s]),
                      [(u0, runs[i] / TILE), (u1, runs[i] / TILE), (u1, runs[i + 1] / TILE), (u0, runs[i + 1] / TILE)])
    if caps:
        part.face(list(reversed(rows[0])))
        part.face(rows[-1])
    return part.make(name, mat_name, smooth=smooth)


def frames_along(points):
    """A side and an up direction at every point of a path."""
    pts = [Vector(p) for p in points]
    side = None
    out = []
    for i, p in enumerate(pts):
        tangent = (pts[min(i + 1, len(pts) - 1)] - pts[max(i - 1, 0)]).normalized()
        if side is None:
            guess = Vector((0, 0, 1)) if abs(tangent.z) < 0.9 else Vector((1, 0, 0))
            side = tangent.cross(guess).normalized()
        else:
            side = (side - tangent * side.dot(tangent)).normalized()
        out.append((side.copy(), tangent.cross(side).normalized()))
    return out


def beam(name, mat_name, points, width, height, column=0, jitter=0.0, rng=None):
    """A squared timber along a path."""
    sections = []
    for side, up in frames_along(points):
        w, h = width / 2.0, height / 2.0
        if jitter:
            w *= 1.0 + rng.uniform(-jitter, jitter)
            h *= 1.0 + rng.uniform(-jitter, jitter)
        bevel = min(w, h) * 0.22
        sections.append([side * x + up * y for x, y in (
            (-w, -h + bevel), (-w + bevel, -h), (w - bevel, -h), (w, -h + bevel),
            (w, h - bevel), (w - bevel, h), (-w + bevel, h), (-w, h - bevel))])
    return sweep(name, mat_name, points, sections, column=column)


def tube(name, mat_name, points, radius, sides=8, smooth=True, column=0):
    """A round spar or rope. radius is a number or one per point."""
    radii = radius if isinstance(radius, (list, tuple)) else [radius] * len(points)
    sections = []
    for (side, up), r in zip(frames_along(points), radii):
        sections.append([(side * math.cos(s / sides * math.tau) + up * math.sin(s / sides * math.tau)) * r
                         for s in range(sides)])
    return sweep(name, mat_name, points, sections, smooth=smooth, column=column)


def splinters(name, end, direction, spread, rng, count=4):
    """The ragged end of a snapped timber."""
    out = []
    direction = Vector(direction).normalized()
    for index in range(count):
        base = Vector(end) + Vector((rng.uniform(-spread, spread), rng.uniform(-spread, spread),
                                     rng.uniform(-spread, spread))) * 0.5
        tip = base + direction * rng.uniform(6, 22) + Vector((rng.uniform(-4, 4), rng.uniform(-4, 4), rng.uniform(-4, 4)))
        out.append(tube("%s%d" % (name, index), "WreckWood", [base - direction * 3, tip],
                        [rng.uniform(2.0, 3.6), 0.3], sides=4, smooth=False))
    return out


def sag(start, end, drop, steps=12):
    start, end = Vector(start), Vector(end)
    return [start.lerp(end, i / steps) - Vector((0, 0, drop * 4.0 * (i / steps) * (1 - i / steps)))
            for i in range(steps + 1)]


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


def export(name, objects):
    obj = join(name, objects)
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.export_scene.gltf(filepath=os.path.join(OUT, name + ".glb"), export_format="GLB",
                              use_selection=True, export_apply=True)
    mesh = obj.data
    mesh.calc_loop_triangles()
    print("EXPORTED", name, "triangles", len(mesh.loop_triangles), "slots", [m.name for m in mesh.materials])


# --------------------------------------------------------------------------
# The hull. Her length runs along y with the bow at +y, and the shore is towards -x.
# She lies heeled that way, and amidships that side has been stove in.

HEEL = math.radians(13.0)
STERN, BOW = -720.0, 750.0
# A cross-section of one side, keel to rail, as shares of half-beam and depth.
SECTION = ((0.0, 0.0), (0.38, 0.03), (0.68, 0.11), (0.88, 0.26), (0.97, 0.45), (1.0, 0.66), (0.98, 0.85), (0.95, 1.0))
# How far to either side of the middle the near side is wholly gone, and then broken down.
BREACH, BROKEN = 185.0, 390.0


def half_beam(y):
    if y > 0:
        return 232.0 * max(0.03, 1.0 - (y / 775.0) ** 2.2) ** 0.75
    return 232.0 * (1.0 - (-y / 900.0) ** 3.0) ** 0.7


def depth(y):
    return 238.0 + 85.0 * (y / BOW) ** 2


def keel_rise(y):
    return 135.0 * max(0.0, (y - 460.0) / 290.0) ** 2


def section(u):
    u = min(1.0, max(0.0, u)) * (len(SECTION) - 1)
    i = min(int(u), len(SECTION) - 2)
    t = u - i
    pts = [Vector((x, z, 0)) for x, z in SECTION]
    a = pts[max(i - 1, 0)]
    b, c = pts[i], pts[i + 1]
    d = pts[min(i + 2, len(pts) - 1)]
    p = 0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t * t * t)
    return p.x, p.y


def heeled(x, y, z):
    return Vector((x * math.cos(HEEL) - z * math.sin(HEEL), y, x * math.sin(HEEL) + z * math.cos(HEEL) - 6.0))


def skin(side, y, u, out=0.0):
    """A point on one side of the hull, pushed out (or in) from its surface."""
    fx, fz = section(u)
    ax, az = section(u - 0.02)
    bx, bz = section(u + 0.02)
    tangent = Vector(((bx - ax) * half_beam(y), (bz - az) * depth(y))).normalized()
    nx, nz = tangent.y, -tangent.x
    x = side * (fx * half_beam(y) + nx * out)
    z = keel_rise(y) + fz * depth(y) + nz * out
    return heeled(x, y, z)


def rib_top(side, y, rng):
    """How far up the frame at y still stands."""
    if side < 0:
        if abs(y) < BREACH:
            return 0.1
        if abs(y) < BROKEN:
            return rng.uniform(0.28, 0.62)
        return rng.choice((rng.uniform(0.7, 0.92), 1.06))
    return rng.choice((1.07, 1.1, 1.0, rng.uniform(0.82, 0.95)))


def ribs(rng):
    parts = []
    y = STERN + 55.0
    index = 0
    while y < BOW - 50.0:
        for side in (-1, 1):
            top = rib_top(side, y, rng)
            steps = max(3, int(top * 16))
            points = []
            for i in range(steps + 1):
                u = top * i / steps
                if u <= 1.0:
                    points.append(skin(side, y, u, -9.0))
                else:
                    # Timberheads standing proud of the rail.
                    points.append(skin(side, y, 1.0, -9.0) + heeled(0, 0, (u - 1.0) * depth(y)) - heeled(0, 0, 0))
            parts.append(beam("rib", "WreckWood", points, 13.0, 15.0, column=index % 9, jitter=0.12, rng=rng))
            if top < 0.98 and top > 0.15:
                parts += splinters("ribend", points[-1], points[-1] - points[-2], 10.0, rng, 3)
        y += rng.uniform(82.0, 96.0)
        index += 1
    return parts


def strake(side, u0, u1, y0, y1, rng, name="plank", thick=5.0, out=1.0, column=0):
    """One length of planking with its ends broken off at a slant."""
    steps = max(2, int((y1 - y0) / 55.0) + 1)
    slant = [rng.uniform(-24, 24) for _ in range(4)]
    points, sections = [], []
    for i in range(steps + 1):
        y = y0 + (y1 - y0) * i / steps
        ya, yb = y, y
        if i == 0:
            ya, yb = y + slant[0], y + slant[1]
        elif i == steps:
            ya, yb = y + slant[2], y + slant[3]
        corners = (skin(side, ya, u0, out), skin(side, ya, u0, out + thick),
                   skin(side, yb, u1, out + thick), skin(side, yb, u1, out))
        middle = (corners[0] + corners[2]) * 0.5
        points.append(middle)
        sections.append([c - middle for c in corners])
    return sweep(name, "WreckWood", points, sections, column=column)


def planking(rng, laid):
    """laid collects (side, u0, u1, y0, y1) of every plank, for what grows on them."""
    parts = []
    strakes = 7
    for side in (-1, 1):
        for k in range(strakes):
            u0 = 0.07 + k * 0.133
            u1 = u0 + 0.122
            y = STERN
            while y < BOW - 40:
                length = rng.uniform(150, 420)
                end = min(BOW - 10, y + length)
                spans = [(y, end)]
                if side < 0:
                    # Stove in amidships on the shore side; ragged toward the ends.
                    gap = BROKEN + (k - 3) * 28.0 + rng.uniform(-60, 40)
                    spans = [(a, b) for a, b in ((y, min(end, -gap)), (max(y, gap), end)) if b - a > 60]
                    if rng.random() < 0.18 + 0.05 * k:
                        spans = []
                else:
                    # A hole or two low on the seaward side.
                    if k in (1, 2) and y < 330 < end:
                        spans = [(a, b) for a, b in ((y, 230), (410, end)) if b - a > 50]
                    elif rng.random() < (0.07 if k < 5 else 0.28):
                        spans = []
                for a, b in spans:
                    parts.append(strake(side, u0, u1, a, b, rng, column=rng.randrange(9)))
                    laid.append((side, u0, u1, a, b))
                y = end + rng.uniform(1, 5)
    # The wale and what is left of the rail.
    for side, spans in ((1, ((STERN, -90), (-40, 520), (545, BOW - 20))), (-1, ((STERN, -BROKEN - 20), (BROKEN + 40, BOW - 20)))):
        for a, b in spans:
            parts.append(strake(side, 0.84, 0.9, a, b, rng, "wale", thick=7.0, out=5.0, column=2))
            rail = [skin(side, a + (b - a) * i / 14.0, 1.0, -4.0) for i in range(15)]
            parts.append(beam("rail", "WreckWood", rail, 20.0, 9.0, column=5))
            parts += splinters("railend", rail[-1], rail[-1] - rail[-2], 8.0, rng, 3)
    # The transom, boarded across the stern.
    for k in range(6):
        u = 0.12 + k * 0.15
        left, right = skin(-1, STERN, u, 0.0), skin(1, STERN, u, 0.0)
        if k > 2:
            left = left.lerp(right, rng.uniform(0.2, 0.55))
        parts.append(beam("transom", "WreckWood", [left, left.lerp(right, 0.5), right], 5.0, 27.0, column=k))
    return parts


def backbone(rng):
    parts = []
    keel = [heeled(0, y, keel_rise(y) - 12.0) for y in [STERN + i * (BOW - STERN) / 30.0 for i in range(31)]]
    parts.append(beam("keel", "WreckWood", keel, 28.0, 30.0, column=1))
    stem = [heeled(0, BOW - 60, keel_rise(BOW - 60) - 10), heeled(0, BOW - 8, keel_rise(BOW) - 2),
            heeled(0, BOW + 18, keel_rise(BOW) + 70), heeled(0, BOW + 30, depth(BOW) + 70),
            heeled(0, BOW + 28, depth(BOW) + 190)]
    parts.append(beam("stem", "WreckWood", stem, 26.0, 34.0, column=4))
    parts += splinters("stemend", stem[-1], (0, 0, 1), 12.0, rng, 5)
    post = [heeled(0, STERN - 8, -18), heeled(0, STERN - 14, depth(STERN) * 0.5), heeled(0, STERN - 20, depth(STERN) + 45)]
    parts.append(beam("sternpost", "WreckWood", post, 24.0, 30.0, column=6))
    # The rudder, sprung from its lower hanging.
    parts.append(beam("rudder", "WreckWood", [heeled(14, STERN - 48, -4), heeled(26, STERN - 40, 175)], 9.0, 54.0, column=7))
    for z in (45.0, 150.0):
        parts.append(beam("strap", "WreckIron", [heeled(2, STERN - 14, z), heeled(22, STERN - 44, z + 3)], 14.0, 4.0))
    return parts


def decks(rng):
    parts = []

    def across(y, u, reach=1.0, droop=0.0):
        far, near = skin(1, y, u, -12.0), skin(-1, y, u, -12.0)
        end = far.lerp(near, reach)
        end.z -= droop
        return [far, far.lerp(end, 0.5), end]

    # What is left of the quarterdeck aft and the foredeck forward.
    for y in (-655.0, -560.0, -465.0):
        parts.append(beam("deckbeam", "WreckWood", across(y, 0.78), 14.0, 17.0, column=rng.randrange(9)))
    for y in (470.0, 570.0):
        parts.append(beam("forebeam", "WreckWood", across(y, 0.84), 13.0, 15.0, column=rng.randrange(9)))
    for k in range(9):
        t = 0.06 + k * 0.11
        if rng.random() < 0.3:
            continue
        for y0, y1, u in ((STERN + 5, rng.uniform(-520, -420), 0.78), (rng.uniform(455, 500), rng.uniform(560, 640), 0.84)):
            pts = []
            for y in (y0, (y0 + y1) / 2, y1):
                line = across(y, u)
                point = line[0].lerp(line[2], t)
                point.z += 11.0
                pts.append(point)
            parts.append(beam("deck", "WreckWood", pts, 22.0, 4.0, column=k))
    # Snapped beams hanging into the hold.
    for y, reach, droop in ((250.0, 0.42, 70.0), (-300.0, 0.3, 25.0), (80.0, 0.16, 8.0)):
        points = across(y, 0.78, reach, droop)
        parts.append(beam("snapped", "WreckWood", points, 14.0, 17.0, column=3))
        parts += splinters("snappedend", points[-1], points[-1] - points[-2], 12.0, rng, 4)
    # A knee or two still bolted to the side.
    for y in (-190.0, 40.0, 190.0, 330.0):
        a, b = skin(1, y, 0.78, -14.0), skin(1, y, 0.55, -14.0)
        elbow = a + (b - a) * 0.2 + Vector((-34, 0, -8))
        parts.append(beam("knee", "WreckWood", [b, elbow, a + Vector((-55, 0, 2))], 11.0, 14.0, column=8))
    return parts


def masts(rng):
    parts = []
    foot = heeled(25, 130, -10)
    lean = Vector((0.07, -0.42, 0.9)).normalized()
    length = 660.0
    top = foot + lean * length
    mast = [foot + lean * (length * i / 8.0) for i in range(9)]
    parts.append(tube("mast", "WreckWood", mast, [19 - i * 0.7 for i in range(9)], sides=10, column=2))
    parts += splinters("masthead", top, lean, 18.0, rng, 9)
    for at in (150.0, 355.0, 560.0):
        centre = foot + lean * at
        parts.append(tube("band", "WreckIron", [centre - lean * 6, centre + lean * 6], 20.5 - at / 100.0, sides=10, smooth=False))
    # The yard, one end dropped, with what is left of the sail.
    middle = foot + lean * 505.0 + Vector((-18, 0, 0))
    along = Vector((0.24, 0.93, 0.2)).normalized()
    left, right = middle - along * 215.0, middle + along * 180.0
    parts.append(tube("yard", "WreckWood", [left, middle, right], [6.0, 9.5, 6.5], sides=8, column=4))
    parts += splinters("yardend", right, along, 8.0, rng, 4)
    parts += sail(left, right, rng)
    # Rigging: some still taut, some hanging.
    stem_head = heeled(0, BOW + 28, depth(BOW) + 150)
    for a, b, drop in ((top - lean * 40, stem_head, 28.0), (top - lean * 40, skin(1, -470, 1.0), 34.0),
                       (foot + lean * 505, skin(1, 420, 1.0), 62.0), (left, skin(-1, -520, 0.9), 85.0),
                       (middle, middle + Vector((-70, -30, -330)), 12.0), (right, skin(1, -120, 0.98), 45.0)):
        parts.append(tube("rope", "WreckRope", sag(a, b, drop), 2.3, sides=5))
    # The bowsprit.
    root = heeled(0, BOW - 20, depth(BOW) + 8)
    tip = root + Vector((-8, 270, 105))
    parts.append(tube("bowsprit", "WreckWood", [root, root.lerp(tip, 0.5), tip], [12.0, 10.0, 7.0], sides=8, column=6))
    parts += splinters("spritend", tip, tip - root, 7.0, rng, 4)
    parts.append(tube("bobstay", "WreckRope", sag(tip, heeled(0, BOW + 22, 70), 40.0), 2.6, sides=5))
    return parts


def sail(left, right, rng):
    """A torn rag of canvas hanging from the yard."""
    part = Part()
    columns, rows = 26, 18
    hang = [rng.uniform(0.35, 1.0) for _ in range(7)]
    grid = []
    for j in range(rows + 1):
        row = []
        for i in range(columns + 1):
            t = i / columns
            k = t * (len(hang) - 1)
            n = min(int(k), len(hang) - 2)
            long = hang[n] + (hang[n + 1] - hang[n]) * (k - n)
            long *= 1.0 + 0.2 * mnoise.noise(Vector((t * 9.0, 1.3, 0)))
            drop = 235.0 * long * j / rows
            point = left.lerp(right, 0.04 + 0.7 * t)
            fold = math.sin(t * 17.0 + j * 0.25) * 9.0 * (j / rows) + mnoise.noise(Vector((t * 5, j * 0.4, 2))) * 14 * (j / rows)
            point += Vector((-26.0 * math.sin(math.pi * j / rows) + fold, 0, -drop - 6))
            row.append(part.vert(point))
        grid.append(row)
    for j in range(rows):
        for i in range(columns):
            # Holes, and tears that run further the lower they are.
            if mnoise.noise(Vector((i * 0.33 + 4.0, j * 0.23, 0.5))) > 0.32 - 0.2 * j / rows:
                continue
            part.face((grid[j][i], grid[j][i + 1], grid[j + 1][i + 1], grid[j + 1][i]),
                      [(i / columns * 2, j / rows * 2), ((i + 1) / columns * 2, j / rows * 2),
                       ((i + 1) / columns * 2, (j + 1) / rows * 2), (i / columns * 2, (j + 1) / rows * 2)])
    return [part.make("sail", "WreckSail", smooth=True, solid=False)]


def weed(rng):
    """Wrack hanging off whatever the sea has had hold of."""
    part = Part()

    def strand(start, length, width):
        yaw = rng.uniform(0, math.tau)
        side = Vector((math.cos(yaw), math.sin(yaw), 0)) * width / 2
        drift = Vector((rng.uniform(-14, 14), rng.uniform(-14, 14), 0))
        previous = None
        for i in range(5):
            t = i / 4.0
            centre = Vector(start) + drift * t * t - Vector((0, 0, length * t))
            centre.z = max(centre.z, 1.5)
            pair = (part.vert(centre - side * (1 - t * 0.75)), part.vert(centre + side * (1 - t * 0.75)))
            if previous:
                part.face((previous[0], previous[1], pair[1], pair[0]))
            previous = pair

    for _ in range(90):
        side = rng.choice((1, 1, -1))
        y = rng.uniform(STERN + 30, BOW - 60)
        if side < 0 and abs(y) < BROKEN:
            continue
        u = rng.choice((1.0, 0.9, rng.uniform(0.4, 0.8)))
        at = skin(side, y, u, 7.0)
        for _ in range(rng.randint(1, 4)):
            strand(at + Vector((rng.uniform(-5, 5), rng.uniform(-8, 8), 0)), rng.uniform(18, 85), rng.uniform(3, 9))
    return [part.make("weed", "WreckWeed", solid=False)]


def barnacles(rng, laid):
    parts = []
    part = Part()
    low = [plank for plank in laid if plank[1] < 0.35]
    for _ in range(1100):
        side, u0, u1, y0, y1 = rng.choice(low)
        # They crowd low down and in patches.
        y = rng.uniform(y0 + 12, y1 - 12)
        u = rng.uniform(u0 + 0.01, u1 - 0.01)
        if mnoise.noise(Vector((y / 90.0, u * 7.0, side))) < 0.08:
            continue
        at = skin(side, y, u, 5.6)
        out = (skin(side, y, u, 12.0) - at).normalized()
        a = out.orthogonal().normalized()
        b = out.cross(a)
        r = rng.uniform(1.6, 4.6)
        base = [part.vert(at + (a * math.cos(i / 6 * math.tau) + b * math.sin(i / 6 * math.tau)) * r) for i in range(6)]
        tip = [part.vert(at + out * r * 0.9 + (a * math.cos(i / 6 * math.tau) + b * math.sin(i / 6 * math.tau)) * r * 0.4)
               for i in range(6)]
        for i in range(6):
            j = (i + 1) % 6
            part.face((base[i], base[j], tip[j], tip[i]))
        part.face(tip)
    parts.append(part.make("barnacles", "WreckShell", solid=True))
    return parts


def litter(rng):
    """Planks and a spar thrown down on the reef, and her anchor. Nothing here is too high to step over."""
    parts = []
    spots = []
    for x0, x1, y0, y1, count in ((-640, -330, -720, -260, 7), (-620, -340, 420, 900, 6), (270, 470, -800, 800, 8),
                                  (-190, 60, 250, 420, 3), (-170, 40, -420, -230, 3)):
        for _ in range(count):
            spots.append((rng.uniform(x0, x1), rng.uniform(y0, y1)))
    for x, y in spots:
        yaw = rng.uniform(0, math.tau)
        half = Vector((math.cos(yaw), math.sin(yaw), 0)) * rng.uniform(35, 120)
        centre = Vector((x, y, rng.uniform(1.0, 4.0)))
        a, b = centre - half, centre + half + Vector((0, 0, rng.uniform(-2, 8)))
        parts.append(beam("litter", "WreckWood", [a, centre, b], rng.uniform(16, 24), rng.uniform(4, 7), column=rng.randrange(9)))
        parts += splinters("litterend", b, b - a, 6.0, rng, 3)
    spar = [Vector((-420, 300, 9)), Vector((-480, 560, 11)), Vector((-545, 830, 7))]
    parts.append(tube("spar", "WreckWood", spar, [11.0, 10.0, 7.0], sides=8, column=5))
    parts += splinters("sparend", spar[0], spar[0] - spar[1], 8.0, rng, 5)
    # The anchor, lying where it fell from the bow.
    crown, head = Vector((-235, 760, 7)), Vector((-400, 650, 15))
    parts.append(tube("shank", "WreckIron", [crown, head], 6.5, sides=8))
    across = Vector((0.55, -0.83, 0.0)).normalized()
    for sign in (-1, 1):
        elbow = crown + across * 42 * sign + Vector((-14, -9, 0))
        tip = crown + across * 62 * sign + Vector((-46, -30, 3))
        parts.append(tube("arm", "WreckIron", [crown, elbow, tip], [6.5, 5.5, 3.0], sides=7))
        parts.append(tube("fluke", "WreckIron", [elbow.lerp(tip, 0.5), tip + Vector((-10, -7, 1))], [11.0, 0.8], sides=4, smooth=False))
    parts.append(tube("stock", "WreckIron", [head - across * 55, head + across * 55], 5.0, sides=7))
    ring = [head + Vector((-13 - 12 * math.cos(i / 10 * math.tau), -9 - 9 * math.cos(i / 10 * math.tau),
                           12 * math.sin(i / 10 * math.tau))) for i in range(11)]
    parts.append(tube("ring", "WreckIron", ring, 3.0, sides=6))
    # Chain trailing back towards the bow, link by link.
    at = Vector((-430, 628, 8))
    for i in range(17):
        step = Vector((9.5, 6.0 + 4.0 * math.sin(i * 0.5), 0))
        nxt = at + step
        flat = i % 2 == 0
        across = Vector((-step.y, step.x, 0)).normalized() if flat else Vector((0, 0, 1))
        loop = [at.lerp(nxt, 0.5) + step.normalized() * 8.0 * math.cos(k / 8 * math.tau) + across * 4.5 * math.sin(k / 8 * math.tau)
                for k in range(9)]
        parts.append(tube("link", "WreckIron", loop, 1.7, sides=5))
        at = nxt
    return parts


def hull():
    reset()
    rng = random.Random(1887)
    laid = []
    parts = backbone(rng) + ribs(rng) + planking(rng, laid) + decks(rng) + masts(rng) + litter(rng)
    parts += weed(rng) + barnacles(rng, laid)
    # Rope, canvas and weed are only seen: they must not snag anybody walking in.
    solid = [obj for obj in parts if obj.data.materials[0].name in ("WreckWood", "WreckIron")]
    export("SM_WreckRigging", [obj for obj in parts if obj not in solid])
    export("SM_WreckHull", solid)


# --------------------------------------------------------------------------
# The sea chest. Its front is +x and its length runs along y. The lid is its own
# mesh, with the origin on the hinge at the back.
CHEST_DEEP, CHEST_LONG, CHEST_HIGH = 56.0, 104.0, 46.0


def slab(name, mat_name, centre, size, column=0):
    """A square-edged board or strap, its grain along its longest side."""
    centre, size = Vector(centre), Vector(size)
    axis = max(range(3), key=lambda i: size[i])
    step = Vector([size[i] / 2 if i == axis else 0 for i in range(3)])
    first, second = [i for i in range(3) if i != axis]
    section_points = []
    for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
        offset = Vector((0, 0, 0))
        offset[first] = a * size[first] / 2
        offset[second] = b * size[second] / 2
        section_points.append(offset)
    return sweep(name, mat_name, [centre - step, centre + step], [section_points] * 2, column=column)


def chest():
    reset()
    parts = []
    d, w, h = CHEST_DEEP, CHEST_LONG, CHEST_HIGH
    parts.append(slab("floor", "ChestWood", (0, 0, 4), (d - 6, w - 6, 5), 1))
    for k in range(3):
        z = 7.0 + k * 13.0 + 6.5
        for x in (-d / 2 + 2.5, d / 2 - 2.5):
            parts.append(slab("side", "ChestWood", (x, 0, z), (5, w - 4, 12.4), k))
        for y in (-w / 2 + 2.5, w / 2 - 2.5):
            parts.append(slab("end", "ChestWood", (0, y, z), (d - 8, 5, 12.4), k + 3))
    # Iron: two straps right round, and a cap on every corner.
    for y in (-w * 0.28, w * 0.28):
        parts.append(slab("strapf", "ChestIron", (d / 2 + 0.7, y, h / 2 + 2), (1.6, 6, h - 3)))
        parts.append(slab("strapb", "ChestIron", (-d / 2 - 0.7, y, h / 2 + 2), (1.6, 6, h - 3)))
        parts.append(slab("strapu", "ChestIron", (0, y, 1.2), (d + 3, 6, 1.6)))
    for x in (-d / 2 + 1.5, d / 2 - 1.5):
        for y in (-w / 2 + 1.5, w / 2 - 1.5):
            parts.append(slab("corner", "ChestIron", (x, y, h / 2 + 2), (6.5, 6.5, h - 2)))
    parts.append(slab("lockplate", "ChestBrass", (d / 2 + 1.4, 0, h - 11), (2, 14, 16)))
    # Rope beckets at the ends.
    for sign in (-1, 1):
        y = sign * (w / 2 + 1)
        loop = [Vector((x, y + sign * 7 * math.sin(math.pi * i / 8), h - 14 - 9 * math.sin(math.pi * i / 8)))
                for i, x in enumerate([-13 + 26 * i / 8 for i in range(9)])]
        parts.append(tube("becket", "WreckRope", loop, 2.4, sides=6))
    # What is inside: a rack of flare shells, a folded chart and a tin of spirit.
    rng = random.Random(5)
    for i in range(6):
        y = -34 + i * 7.6
        parts.append(tube("shell", "ChestShell", [Vector((-8, y, 30)), Vector((13, y + rng.uniform(-2, 2), 30.5))], 3.4, sides=10))
        parts.append(tube("cap", "ChestBrass", [Vector((13, y, 30.5)), Vector((17, y, 30.6))], 3.7, sides=10, smooth=False))
    parts.append(slab("rack", "ChestWood", (3, -15, 24), (30, 52, 5), 7))
    parts.append(slab("cloth", "WreckSail", (-2, 28, 28), (36, 30, 12)))
    parts.append(tube("tin", "ChestBrass", [Vector((4, 30, 33)), Vector((4, 30, 41))], 9.0, sides=12, smooth=False))
    export("SM_WreckChest", parts)


def lid():
    reset()
    parts = []
    d, w = CHEST_DEEP + 2.0, CHEST_LONG + 2.0
    rise = 17.0

    def arc(t, drop=0.0):
        # Across the lid from the hinge to the front, over the top.
        return Vector((d * t, 0, 4.0 + (rise - drop) * math.sin(math.pi * (0.08 + 0.84 * t))))

    boards = 6
    for k in range(boards):
        t0, t1 = k / boards + 0.006, (k + 1) / boards - 0.006
        a, b = arc(t0), arc(t1)
        inner0, inner1 = arc(t0, 4.5), arc(t1, 4.5)
        corners = (a, b, inner1, inner0)
        middle = (a + b + inner1 + inner0) * 0.25
        points = [middle + Vector((0, y, 0)) for y in (-w / 2, w / 2)]
        parts.append(sweep("board", "ChestWood", points, [[c - middle for c in corners]] * 2, column=k))
    # The ends of the vault, the lip and the straps.
    for y in (-w / 2 + 2.0, w / 2 - 2.0):
        part = Part()
        ring = [arc(i / 10, 2.0) for i in range(11)] + [Vector((d, 0, 0)), Vector((0, 0, 0))]
        front = [part.vert(p + Vector((0, y - 2, 0))) for p in ring]
        back = [part.vert(p + Vector((0, y + 2, 0))) for p in ring]
        part.face(front)
        part.face(list(reversed(back)))
        for i in range(len(ring)):
            j = (i + 1) % len(ring)
            part.face((front[j], front[i], back[i], back[j]))
        parts.append(part.make("gable", "ChestWood"))
    for x in (2.0, d - 2.0):
        parts.append(slab("lip", "ChestWood", (x, 0, 2.5), (4.5, w - 2, 5), 4))
    for y in (-CHEST_LONG * 0.28, CHEST_LONG * 0.28):
        points = [arc(i / 12) + Vector((0, y, 1.2)) for i in range(13)]
        parts.append(beam("lidstrap", "ChestIron", points, 6.0, 1.8))
        parts.append(slab("lidfront", "ChestIron", (d + 0.4, y, 4.5), (1.8, 6, 10)))
    parts.append(slab("hasp", "ChestBrass", (d + 1.2, 0, 1.5), (2.4, 6, 14)))
    export("SM_WreckChestLid", parts)


# --------------------------------------------------------------------------
def smooth(t):
    t = min(1.0, max(0.0, t))
    return t * t * (3 - 2 * t)


def fractal(x, y, scale, octaves=3):
    total, amount = 0.0, 1.0
    for k in range(octaves):
        total += mnoise.noise(Vector((x / scale * 2 ** k + 17.3, y / scale * 2 ** k - 5.1, k * 3.7))) * amount
        amount *= 0.5
    return total


def reef():
    """A shelf of dark rock. Its middle is level enough to walk; its edge is broken and drops away."""
    reset()
    part = Part()
    sectors, rings = 220, 70
    outer = 1.42
    grid = []
    for k in range(rings + 1):
        t = outer * k / rings
        row = []
        for s in range(sectors):
            a = s / sectors * math.tau
            c, n = math.cos(a), math.sin(a)
            rx = wreck.REEF_NEAR if c < 0 else wreck.REEF_FAR
            reach = 1.0 / math.sqrt((c / rx) ** 2 + (n / wreck.REEF_SIDE) ** 2)
            reach *= 1.0 + 0.09 * mnoise.noise(Vector((c * 2.4, n * 2.4, 8.2)))
            x, y = wreck.REEF_AT + c * reach * t, n * reach * t
            z = wreck.BAR_TOP - 1.0 + fractal(x, y, 260.0) * 4.0
            # Towards the shore the way up from the sandbar stays smooth.
            way_in = smooth((abs(math.atan2(math.sin(a - math.pi), math.cos(a - math.pi))) - 0.32) / 0.25)
            crag = smooth((t - 0.62) / 0.2) * (1 - smooth((t - 0.98) / 0.12)) * way_in
            z += crag * max(0.0, fractal(x, y, 130.0) + 0.12) * 62.0
            fall = smooth((t - 0.9) / 0.5)
            z -= fall * 390.0
            z += smooth((t - 0.9) / 0.1) * fractal(x, y, 90.0) * 30.0
            # Small broken ledges, so that no face of the edge reads as a flat sheet.
            z += smooth((t - 0.6) / 0.25) * way_in * (abs(fractal(x, y, 55.0, 2)) * 17.0 - 5.0)
            row.append(part.vert((x, y, z)))
            if k == 0:
                break
        grid.append(row)
    for s in range(sectors):
        part.face((grid[0][0], grid[1][s], grid[1][(s + 1) % sectors]))
    for k in range(1, rings):
        for s in range(sectors):
            j = (s + 1) % sectors
            part.face((grid[k][s], grid[k + 1][s], grid[k + 1][j], grid[k][j]))
    export("SM_WreckReef", [part.make("SM_WreckReef", "WreckReef", smooth=True, solid=False, upward=True)])


def sandbar():
    """The causeway: buried in the turf where it starts, then a ridge of wet sand out to the reef."""
    reset()
    part = Part()
    step = 36.0
    length = int((wreck.BAR_END - wreck.BAR_START) / step) + 1
    across = 40
    grid = []
    for i in range(length + 1):
        r = wreck.BAR_START + (wreck.BAR_END - wreck.BAR_START) * i / length
        half = 205.0 + 45.0 * mnoise.noise(Vector((r / 420.0, 3.3, 0.0)))
        # It spreads where it meets the shore and where it meets the reef.
        half += 90.0 * (1 - smooth((r - wreck.BAR_START) / 600.0)) + 130.0 * smooth((r - wreck.BAR_END + 380.0) / 380.0)
        row = []
        for j in range(across + 1):
            v = (j / across) * 2.0 - 1.0
            side = wreck.bend(r) + v * half * 1.95
            u = abs(v) * 1.95
            level = wreck.BAR_TOP - 2.0 + fractal(r, side, 300.0, 2) * 5.0
            # Sand ripples across the way the water drains off.
            level += math.sin(r / 15.0 + fractal(r, side, 190.0) * 4.0) * 1.5 * smooth((r - wreck.COAST + 260.0) / 200.0)
            level -= smooth((u - 0.25) / 0.75) * 13.0
            top = max(wreck.ground(r, side) - 7.0, level)
            top -= smooth((u - 0.95) / 0.95) * 190.0
            row.append(part.vert((r, side, top)))
        grid.append(row)
    for i in range(length):
        for j in range(across):
            part.face((grid[i][j], grid[i + 1][j], grid[i + 1][j + 1], grid[i][j + 1]))
    export("SM_WreckBar", [part.make("SM_WreckBar", "WreckSand", smooth=True, solid=False, upward=True)])


hull()
chest()
lid()
reef()
sandbar()
