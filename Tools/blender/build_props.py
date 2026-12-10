"""Models the keeper's gloved hand, the distant steamer and the breaker box.

    blender --background --python-exit-code 1 --python Tools/blender/build_props.py -- <output folder>

Everything is exported as .glb. Material slot names are what the Unreal import
script matches its materials against.
"""
import math
import os
import sys

import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Vector, noise as mnoise
from mathutils.bvhtree import BVHTree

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


def mesh_object(name, mat_name, verts, faces, smooth=False, uv=True):
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata([tuple(v) for v in verts], [], [tuple(f) for f in faces])
    mesh.materials.append(material(mat_name))
    for polygon in mesh.polygons:
        polygon.use_smooth = smooth
    mesh.update()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    if uv:
        box_uv(obj)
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


def block(name, mat_name, size, location, rotation=None, bevel=0.02, segments=2):
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    bmesh.ops.scale(bm, vec=Vector(size), verts=bm.verts)
    if bevel > 0:
        bmesh.ops.bevel(bm, geom=list(bm.edges), offset=min(bevel, min(size) * 0.3),
                        segments=segments, affect="EDGES", profile=0.5)
    if rotation is not None:
        bmesh.ops.rotate(bm, matrix=rotation, verts=bm.verts)
    bmesh.ops.translate(bm, vec=Vector(location), verts=bm.verts)
    obj = new_object(name, bm, mat_name)
    box_uv(obj)
    return obj


def smooth_path(points, per_segment):
    """Catmull-Rom through the points."""
    pts = [Vector(p) for p in points]
    pts = [pts[0] * 2 - pts[1]] + pts + [pts[-1] * 2 - pts[-2]]
    out = []
    for i in range(1, len(pts) - 2):
        a, b, c, d = pts[i - 1], pts[i], pts[i + 1], pts[i + 2]
        for k in range(per_segment):
            t = k / per_segment
            out.append(0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t
                              + (3 * b - a - 3 * c + d) * t * t * t))
    out.append(pts[-2])
    return out


def tube(name, mat_name, points, radius, sides=6, closed=False, caps=True, smooth=True, uv=True):
    """A pipe along a polyline. `radius` is a number or one number per point."""
    pts = [Vector(p) for p in points]
    count = len(pts)
    radii = radius if isinstance(radius, (list, tuple)) else [radius] * count
    verts, faces = [], []
    normal = None
    for i, p in enumerate(pts):
        before = pts[(i - 1) % count] if (closed or i > 0) else p
        after = pts[(i + 1) % count] if (closed or i < count - 1) else p
        tangent = (after - before).normalized()
        if normal is None:
            # Start every pipe the same way up so equal runs shade alike.
            upright = Vector((0, 0, 1)) if abs(tangent.z) < 0.9 else Vector((1, 0, 0))
            normal = (upright - tangent * upright.dot(tangent)).normalized()
        else:
            normal = (normal - tangent * normal.dot(tangent)).normalized()
        binormal = tangent.cross(normal)
        for s in range(sides):
            a = s / sides * math.tau
            verts.append(p + (normal * math.cos(a) + binormal * math.sin(a)) * radii[i])
    for i in range(count if closed else count - 1):
        k = (i + 1) % count
        for s in range(sides):
            j = (s + 1) % sides
            faces.append((i * sides + s, i * sides + j, k * sides + j, k * sides + s))
    if caps and not closed:
        faces.append(tuple(reversed(range(sides))))
        faces.append(tuple((count - 1) * sides + s for s in range(sides)))
    return mesh_object(name, mat_name, verts, faces, smooth=smooth, uv=uv)


def rod(name, mat_name, start, end, radius, sides=8, smooth=True):
    return tube(name, mat_name, [start, end], radius, sides, smooth=smooth)


def revolve(name, mat_name, profile, sides, origin=(0, 0, 0), axis=(0, 0, 1), smooth=True, squash=1.0):
    """A solid of revolution from (radius, distance along the axis) rings."""
    axis = Vector(axis).normalized()
    turn = Vector((0, 0, 1)).rotation_difference(axis).to_matrix()
    origin = Vector(origin)
    verts, faces = [], []
    for radius, along in profile:
        for i in range(sides):
            a = i / sides * math.tau
            verts.append(origin + turn @ Vector((radius * math.cos(a), radius * math.sin(a) * squash, along)))
    for k in range(len(profile) - 1):
        for i in range(sides):
            j = (i + 1) % sides
            faces.append((k * sides + i, k * sides + j, (k + 1) * sides + j, (k + 1) * sides + i))
    faces.append(tuple(reversed(range(sides))))
    faces.append(tuple((len(profile) - 1) * sides + i for i in range(sides)))
    obj = mesh_object(name, mat_name, verts, faces, smooth=smooth, uv=False)
    if smooth:
        # Keep the rims of drums and washers crisp.
        obj.data.set_sharp_from_angle(angle=math.radians(40))
    box_uv(obj)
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
    mesh = objects[0].data
    mesh.calc_loop_triangles()
    low = [min(v.co[i] for v in mesh.vertices) for i in range(3)]
    high = [max(v.co[i] for v in mesh.vertices) for i in range(3)]
    print("EXPORTED", name, "triangles", len(mesh.loop_triangles),
          "min", [round(c, 3) for c in low], "max", [round(c, 3) for c in high],
          "slots", [m.name for m in mesh.materials])


# --------------------------------------------------------------------------
# The keeper's right hand, modelled around the scanned flashlight.
#
# Everything is in the flashlight's own space (Blender, after the glTF import):
# the lens looks down -Y, so the player's right is -X. Its carrying handle is a
# flat strap 21 x 4 mm centred on x = -0.0007, z = 0.107, free of its posts from
# y = -0.045 to 0.108, with the switch on top of its front end (y < -0.012).
BAR_X, BAR_Z = -0.0007, 0.107


def grip(u, y, h):
    """u metres to the player's right of the handle, y along it towards the player, h above it."""
    return Vector((BAR_X - u, y, BAR_Z + h))


# Joints from the knuckle to the tip as (u, y, h), and the thickness at each.
FINGERS = [
    ([(0.027, 0.0742, 0.0150), (-0.0180, 0.0736, 0.0130), (-0.0225, 0.0722, -0.0105), (-0.0070, 0.0705, -0.0160)],
     [0.0120, 0.0110, 0.0102, 0.0090]),
    ([(0.026, 0.0500, 0.0170), (-0.0200, 0.0500, 0.0142), (-0.0245, 0.0500, -0.0115), (-0.0060, 0.0500, -0.0185)],
     [0.0123, 0.0112, 0.0104, 0.0092]),
    ([(0.028, 0.0263, 0.0155), (-0.0180, 0.0265, 0.0130), (-0.0222, 0.0271, -0.0110), (-0.0050, 0.0278, -0.0168)],
     [0.0118, 0.0108, 0.0100, 0.0088]),
    ([(0.034, 0.0040, 0.0112), (-0.0115, 0.0036, 0.0102), (-0.0185, 0.0047, -0.0095), (-0.0035, 0.0065, -0.0148)],
     [0.0108, 0.0098, 0.0091, 0.0081]),
]
THUMB = ([(0.080, 0.070, -0.002), (0.047, 0.0915, -0.0125), (0.0225, 0.0935, -0.0215), (0.0040, 0.0845, -0.0225)],
         [0.0190, 0.0140, 0.0118, 0.0096])
WRIST = grip(0.097, 0.048, 0.005)
ARM = Vector((-0.71, 0.60, -0.37)).normalized()  # from the wrist back to the elbow


class Field:
    """A signed distance field on a regular grid; negative is inside."""

    def __init__(self, low, high, step):
        self.low, self.step = np.array(low), step
        self.axes = [np.arange(low[i], high[i] + step, step) for i in range(3)]
        self.shape = tuple(len(a) for a in self.axes)

    def empty(self):
        return np.full(self.shape, 0.05, dtype=np.float32)

    def window(self, centre_low, centre_high, margin):
        slices = []
        for i in range(3):
            a = max(0, int((centre_low[i] - margin - self.low[i]) / self.step))
            b = min(self.shape[i], int((centre_high[i] + margin - self.low[i]) / self.step) + 2)
            slices.append(slice(a, b))
        grids = np.meshgrid(*[self.axes[i][slices[i]] for i in range(3)], indexing="ij")
        return tuple(slices), grids

    def capsule(self, target, a, b, ra, rb, blend, flat=1.0, flat_axis=None):
        """Adds a tapered capsule; `flat` squashes its section along `flat_axis`."""
        a, b = np.array(a), np.array(b)
        margin = max(ra, rb) + blend + 0.006
        where, (x, y, z) = self.window(np.minimum(a, b), np.maximum(a, b), margin)
        offset = [x - a[0], y - a[1], z - a[2]]
        ab = b - a
        length = max(float(ab @ ab), 1e-12)
        t = np.clip((offset[0] * ab[0] + offset[1] * ab[1] + offset[2] * ab[2]) / length, 0.0, 1.0)
        away = [offset[i] - t * ab[i] for i in range(3)]
        if flat_axis is not None:
            n = np.array(flat_axis)
            across = away[0] * n[0] + away[1] * n[1] + away[2] * n[2]
            away = [away[i] + across * n[i] * (1.0 / flat - 1.0) for i in range(3)]
        d = np.sqrt(away[0] ** 2 + away[1] ** 2 + away[2] ** 2) - (ra + (rb - ra) * t)
        if flat_axis is not None:
            d *= (1.0 + flat) / 2.0
        target[where] = smooth_min(target[where], d.astype(np.float32), blend)


def smooth_min(a, b, k):
    if k <= 0:
        return np.minimum(a, b)
    h = np.maximum(k - np.abs(a - b), 0.0) / k
    return np.minimum(a, b) - h * h * k * 0.25


def surface_nets(field, grid):
    """Turns the zero level of the field into quads."""
    nx, ny, nz = field.shape
    cells = (nx - 1, ny - 1, nz - 1)
    corners = [(i, j, k) for i in (0, 1) for j in (0, 1) for k in (0, 1)]
    total = np.zeros(cells + (3,), dtype=np.float32)
    count = np.zeros(cells, dtype=np.uint8)

    def shifted(c):
        return field[c[0]:nx - 1 + c[0], c[1]:ny - 1 + c[1], c[2]:nz - 1 + c[2]]

    for a in corners:
        for axis in range(3):
            if a[axis]:
                continue
            b = tuple(1 if i == axis else a[i] for i in range(3))
            fa, fb = shifted(a), shifted(b)
            at = np.nonzero((fa < 0) != (fb < 0))
            t = fa[at] / (fa[at] - fb[at])
            for i in range(3):
                total[at + (np.full(len(t), i),)] += a[i] + t * (b[i] - a[i])
            count[at] += 1
    used = np.nonzero(count)
    verts = grid.low + (np.stack(used, 1) + total[used] / count[used][:, None]) * grid.step
    index = np.full(cells, -1, dtype=np.int64)
    index[used] = np.arange(len(verts))

    quads = []
    for axis in range(3):
        u, v = (axis + 1) % 3, (axis + 2) % 3
        low = [slice(1, -1)] * 3
        high = [slice(1, -1)] * 3
        low[axis], high[axis] = slice(0, -1), slice(1, None)
        fa, fb = field[tuple(low)], field[tuple(high)]
        at = np.nonzero((fa < 0) != (fb < 0))
        base = np.stack(at, 1)
        base[:, u] += 1
        base[:, v] += 1
        ring = []
        for du, dv in ((-1, -1), (0, -1), (0, 0), (-1, 0)):
            c = base.copy()
            c[:, u] += du
            c[:, v] += dv
            ring.append(index[c[:, 0], c[:, 1], c[:, 2]])
        q = np.stack(ring, 1)
        flip = fa[at] >= 0
        q[flip] = q[flip][:, ::-1]
        quads.append(q)
    return verts, np.concatenate(quads)


def relax(verts, quads, rounds, amount):
    edges = np.concatenate([quads[:, [i, (i + 1) % 4]] for i in range(4)])
    ends = np.concatenate([edges, edges[:, ::-1]])
    degree = np.bincount(ends[:, 0], minlength=len(verts))[:, None]
    for _ in range(rounds):
        mean = np.stack([np.bincount(ends[:, 0], weights=verts[ends[:, 1], i], minlength=len(verts))
                         for i in range(3)], 1) / np.maximum(degree, 1)
        verts = verts + (mean - verts) * amount
    return verts


def finger_frame(joint):
    """The direction that points away from the handle at a finger joint."""
    out = Vector((joint.x - BAR_X, 0.0, joint.z - BAR_Z))
    return out.normalized()


def glove_field():
    grid = Field((-0.180, -0.016, 0.054), (0.044, 0.132, 0.160), 0.0009)
    palm = grid.empty()
    up = Vector((0, 0, 1))
    knuckles = [grip(*joints[0]) for joints, _ in FINGERS]
    for knuckle, along in zip(knuckles, (0.019, 0.007, -0.006, -0.018)):
        grid.capsule(palm, WRIST + Vector((0, along, 0)), knuckle, 0.0178, 0.0124, 0.013)
        grid.capsule(palm, knuckle + up * 0.0036, knuckle + up * 0.0036, 0.0106, 0.0106, 0.005)
    # Heel of the hand, and the web between the thumb and the first finger.
    grid.capsule(palm, WRIST + Vector((0, -0.018, -0.005)), knuckles[3] + Vector((-0.006, 0.002, -0.004)),
                 0.0165, 0.0105, 0.012)
    grid.capsule(palm, grip(*THUMB[0][1]), (WRIST + knuckles[0]) * 0.5, 0.0095, 0.012, 0.012)
    # The wrist, flattened, running on into the sleeve.
    flat_axis = (up - ARM * up.dot(ARM)).normalized()
    grid.capsule(palm, WRIST - ARM * 0.004, WRIST + ARM * 0.048, 0.0345, 0.0345, 0.016, 0.76, flat_axis)

    glove = None
    for joints, radii, root_blend in [(j, r, 0.0075) for j, r in FINGERS] + [(THUMB[0], THUMB[1], 0.012)]:
        points = [grip(*j) for j in joints]
        finger = grid.empty()
        for k in range(3):
            grid.capsule(finger, points[k], points[k + 1], radii[k], radii[k + 1], 0.0022)
        for k in (1, 2):
            bump = points[k] + finger_frame(points[k]) * 0.0012
            grid.capsule(finger, bump, bump, radii[k] * 0.99, radii[k] * 0.99, 0.003)
        # Each digit melts into the palm but never into its neighbour.
        joined = smooth_min(palm, finger, root_blend)
        glove = joined if glove is None else np.minimum(glove, joined)
    return grid, glove


def glove_detail(verts, normals):
    """Creases, the knuckle patch and the grain of worn leather, as a push along the normals."""
    push = np.zeros(len(verts))
    for joints, radii in FINGERS + [THUMB]:
        points = [grip(*j) for j in joints]
        for k in (1, 2):
            joint = np.array(points[k])
            axis = np.array(((points[k + 1] - points[k]).normalized() + (points[k] - points[k - 1]).normalized())
                            .normalized())
            outward = np.array(finger_frame(points[k]))
            offset = verts - joint
            near = np.linalg.norm(offset, axis=1) < radii[k] * 1.55
            s = offset @ axis
            back = np.clip((normals @ outward + 0.15) * 1.6, 0.0, 1.0)
            crease = (np.exp(-((s + 0.0002) / 0.0011) ** 2) + 0.7 * np.exp(-((s - 0.0043) / 0.0011) ** 2)
                      + 0.55 * np.exp(-((s + 0.0046) / 0.0010) ** 2))
            swell = np.exp(-((np.abs(s) - 0.0085) / 0.0035) ** 2)
            push += near * back * (-0.00095 * crease + 0.00045 * swell)

    # A second layer of leather over the knuckles.
    u = BAR_X - verts[:, 0]
    h = verts[:, 2] - BAR_Z
    y = verts[:, 1]

    def band(value, low, high, soft):
        return np.clip((value - low) / soft, 0, 1) * np.clip((high - value) / soft, 0, 1)

    patch = band(u, 0.012, 0.039, 0.002) * band(h, 0.010, 0.06, 0.004) * band(y, -0.012, 0.087, 0.003)
    push += patch * 0.0016

    # The leather gathers where the wrist bends.
    wrist = np.array(WRIST)
    arm = np.array(ARM)
    s = (verts - wrist) @ arm
    gather = band(s, -0.016, 0.022, 0.008)
    wobble = np.array([mnoise.noise(Vector(v) * 55.0) for v in verts])
    push += gather * 0.0011 * np.sin(s / 0.0115 * math.tau + wobble * 5.0)

    push += wobble * 0.0007
    push += np.array([mnoise.noise(Vector(v) * 190.0) for v in verts]) * 0.00032
    return push


def stitch(name, mat_name, tree, path, radius=0.00072, lift=0.00045, closed=False, sides=4):
    """A raised seam that follows the surface under the guide points."""
    def project(p):
        spot, normal, _, _ = tree.find_nearest(p)
        return spot + normal * lift

    points = [project(Vector(p)) for p in path]
    for _ in range(2):
        count = len(points)
        smoothed = list(points)
        for i in range(count) if closed else range(1, count - 1):
            smoothed[i] = (points[(i - 1) % count] + points[i] * 2 + points[(i + 1) % count]) / 4
        points = [project(p) for p in smoothed]
    return tube(name, mat_name, points, radius, sides, closed=closed, uv=False)


def glove_seams(tree):
    parts = []
    along_bar = Vector((0, 1, 0))
    for joints, radii in FINGERS + [THUMB]:
        points = [grip(*j) for j in joints]
        path = smooth_path(points, 7)
        sides = []
        for side in (1.0, -1.0):
            line = []
            for i in range(4, len(path)):
                t = i / (len(path) - 1) * 3
                k = min(int(t), 2)
                radius = radii[k] + (radii[k + 1] - radii[k]) * (t - k)
                line.append(path[i] + (finger_frame(path[i]) * 0.55 + along_bar * 0.84 * side) * radius)
            end = (points[3] - points[2]).normalized()
            for angle in (30, 60, 90):
                a = math.radians(angle)
                line.append(points[3] + ((finger_frame(points[3]) * 0.55 + along_bar * 0.84 * side) * math.cos(a)
                                         + end * math.sin(a)) * radii[3])
            sides.append(line)
        parts.append(stitch("seam", "Glove", tree, sides[0] + list(reversed(sides[1]))[1:]))

    # The three stitched ribs on the back of the hand.
    for start, end in ((0.058, 0.062), (0.049, 0.038), (0.040, 0.015)):
        a, b = grip(0.084, start, 0.040), grip(0.040, end, 0.040)
        parts.append(stitch("rib", "Glove", tree, [a.lerp(b, i / 12) for i in range(13)], radius=0.00105))
    # Edge of the knuckle patch, and the hem at the wrist.
    parts.append(stitch("patch", "Glove", tree, [grip(0.0395, -0.002 + i * 0.0042, 0.034) for i in range(20)]))
    side = ARM.cross(Vector((0, 0, 1))).normalized()
    over = side.cross(ARM).normalized()
    ring = [WRIST + ARM * 0.006 + (side * math.cos(i / 40 * math.tau) * 0.043
                                   + over * math.sin(i / 40 * math.tau) * 0.034) for i in range(40)]
    parts.append(stitch("hem", "Glove", tree, ring, radius=0.0016, lift=0.0006, closed=True))
    return parts


def build_glove():
    grid, field = glove_field()
    verts, quads = surface_nets(field, grid)
    verts = relax(verts, quads, 4, 0.55)
    obj = mesh_object("glove", "Glove", verts, quads.tolist(), smooth=True, uv=False)
    normals = np.array([tuple(n.vector) for n in obj.data.vertex_normals])
    verts = verts + normals * glove_detail(verts, normals)[:, None]
    obj.data.vertices.foreach_set("co", verts.astype(np.float32).ravel())
    obj.data.update()

    bpy.context.view_layer.objects.active = obj
    modifier = obj.modifiers.new("fewer", "DECIMATE")
    modifier.ratio = 12000 / (len(quads) * 2)
    modifier.use_collapse_triangulate = True
    bpy.ops.object.modifier_apply(modifier=modifier.name)
    for polygon in obj.data.polygons:
        polygon.use_smooth = True

    tree = BVHTree.FromPolygons([v.co.copy() for v in obj.data.vertices],
                                [list(p.vertices) for p in obj.data.polygons])
    return [obj] + glove_seams(tree)


class Sleeve:
    """The oilskin sleeve as a surface of (distance from the cuff, angle from the top)."""

    SIDES = 44
    # Creases: where, which side is deepest, how slanted, how deep, how wide.
    # Each one only bites into one side, so no two run all the way round.
    FOLDS = [(0.068, 0.5, 0.009, 0.0048, 0.0062), (0.087, 2.5, 0.022, 0.0062, 0.0070),
             (0.108, 5.5, 0.024, 0.0056, 0.0072), (0.158, 1.2, 0.046, 0.0054, 0.0095),
             (0.214, 3.9, 0.030, 0.0085, 0.0092), (0.252, 2.4, 0.040, 0.0095, 0.0105),
             (0.272, 4.9, 0.020, 0.0080, 0.0090), (0.330, 1.7, 0.052, 0.0062, 0.0120),
             (0.395, 5.1, 0.040, 0.0058, 0.0140)]

    def __init__(self):
        elbow = WRIST + ARM * 0.255
        onward = (ARM + Vector((-0.05, 0.30, -0.55))).normalized()
        self.path = smooth_path([WRIST + ARM * 0.017, WRIST + ARM * 0.135, elbow,
                                 elbow + onward * 0.125, elbow + onward * 0.245], 40)
        self.lengths = [0.0]
        for a, b in zip(self.path, self.path[1:]):
            self.lengths.append(self.lengths[-1] + (b - a).length)
        self.length = self.lengths[-1]

    def frame(self, s):
        i = max(0, min(len(self.path) - 2, int(np.searchsorted(self.lengths, s, side="right")) - 1))
        a, b = self.path[i], self.path[i + 1]
        t = (s - self.lengths[i]) / (self.lengths[i + 1] - self.lengths[i])
        tangent = (b - a).normalized()
        top = (Vector((0, 0, 1)) - tangent * tangent.z).normalized()
        return a.lerp(b, t), tangent, top, tangent.cross(top)

    def radius(self, s, angle):
        base = float(np.interp(s, [0.0, 0.02, 0.055, 0.10, 0.18, 0.25, 0.30, 0.38, 0.47],
                               [0.0420, 0.0424, 0.0462, 0.0520, 0.0550, 0.0600, 0.0625, 0.0630, 0.0640]))
        if s < 0.0225:
            return base + 0.0019  # the doubled hem
        loose = min(1.0, max(0.0, (s - 0.052) / 0.03))
        fold = 0.0
        for where, side, slant, depth, width in self.FOLDS:
            x = s - where - slant * math.sin(angle - side)
            strength = 0.06 + 0.94 * max(0.0, math.cos(angle - side)) ** 1.5
            fold += depth * strength * (math.exp(-(x / width) ** 2) - 0.6 * math.exp(-((x - 1.7 * width) / width) ** 2))
        drape = 0.0032 * math.sin(3 * angle + s * 23.0) * math.sin(s * 13.0 + angle)
        lumps = (mnoise.noise(Vector((math.cos(angle) * 1.8, math.sin(angle) * 1.8, s * 19.0))) * 0.0048
                 + mnoise.noise(Vector((math.cos(angle) * 4.5, math.sin(angle) * 4.5, s * 46.0))) * 0.0018)
        return base + loose * (fold + drape + lumps)

    def point(self, s, angle, extra=0.0, radius=None):
        centre, _, top, side = self.frame(s)
        out = top * math.cos(angle) + side * math.sin(angle)
        r = self.radius(s, angle) if radius is None else radius
        # Heavy cloth hangs below the arm.
        sag = float(np.interp(s, [0.0, 0.05, 0.2, 0.3, 0.47], [0.0, 0.002, 0.012, 0.017, 0.018]))
        return centre + out * (r + extra) - Vector((0, 0, sag * (0.5 - 0.5 * math.cos(angle))))

    def loft(self, name, mat_name, rings, close_start=False, close_end=False):
        verts, faces = [], []
        n = self.SIDES
        for ring in rings:
            verts.extend(ring(i / n * math.tau) for i in range(n))
        for k in range(len(rings) - 1):
            for i in range(n):
                j = (i + 1) % n
                faces.append((k * n + i, k * n + j, (k + 1) * n + j, (k + 1) * n + i))
        if close_start:
            faces.append(tuple(reversed(range(n))))
        if close_end:
            faces.append(tuple((len(rings) - 1) * n + i for i in range(n)))
        return mesh_object(name, mat_name, verts, faces, smooth=True, uv=False)

    def parts(self):
        stations = [0.0, 0.011, 0.0215, 0.0235, 0.033, 0.045, 0.054]
        s = 0.059
        while s < 0.34:
            stations.append(s)
            s += 0.0048
        while s < self.length - 0.004:
            stations.append(s)
            s += 0.013
        stations.append(self.length)

        def ring(s, radius=None, extra=0.0):
            return lambda angle: self.point(s, angle, extra, radius)

        # The mouth of the cuff turns inward before running down the outside.
        rings = [ring(0.034, 0.0305), ring(0.004, 0.0335), ring(-0.0012, 0.0405), ring(0.0, extra=-0.0008)]
        rings += [ring(s) for s in stations[1:]]
        parts = [self.loft("sleeve", "Sleeve", rings, close_end=True)]

        # Welded seams along the top and under the arm.
        for angle in (1.25, 4.35):
            path = [self.point(s, angle, 0.0006) for s in stations[3:]]
            parts.append(tube("weld", "Sleeve", path, 0.0017, 4, uv=False))
        parts.append(tube("hemline", "SleeveTrim",
                          [self.point(0.0205, i / 44 * math.tau, 0.0002) for i in range(44)],
                          0.0009, 4, closed=True, uv=False))

        # Cuff strap, its loose tongue and the press stud.
        parts.append(self.loft("strap", "SleeveTrim", [ring(0.0285, extra=-0.001), ring(0.0295, extra=0.0030),
                                                       ring(0.0505, extra=0.0030), ring(0.0515, extra=-0.001)]))
        parts.append(self.tongue(0.15, 1.30, 0.031, 0.049))
        centre = self.point(0.040, 0.98, 0.0062)
        outward = (self.point(0.040, 0.98, 0.02) - centre).normalized()
        parts.append(revolve("stud", "SleeveTrim", [(0.0068, 0.0), (0.0066, 0.0022), (0.0045, 0.0034),
                                                    (0.0016, 0.0038)], 14, centre, outward))
        return parts

    def tongue(self, start, end, near, far):
        steps = 12
        verts, faces = [], []
        for i in range(steps + 1):
            t = i / steps
            angle = start + (end - start) * t
            pinch = 0.0045 * max(0.0, (t - 0.75) / 0.25) ** 2  # rounded end
            lift = 0.0058 + 0.0016 * t * t
            for s, extra in ((near + pinch, 0.002), (near + pinch + 0.001, lift),
                             (far - pinch - 0.001, lift), (far - pinch, 0.002)):
                verts.append(self.point(s, angle, extra))
        for i in range(steps):
            for k in range(3):
                a, b = i * 4 + k, (i + 1) * 4 + k
                faces.append((a, b, b + 1, a + 1))
        faces.append((0, 1, 2, 3))
        faces.append(tuple(steps * 4 + k for k in (3, 2, 1, 0)))
        obj = mesh_object("tongue", "SleeveTrim", verts, faces, uv=False)
        return obj


def smart_uv(obj):
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    if not obj.data.uv_layers:
        obj.data.uv_layers.new(name="UVMap")
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(70), island_margin=0.002)
    bpy.ops.object.mode_set(mode="OBJECT")


def hand():
    reset()
    hand_obj = join("SM_Hand", build_glove() + Sleeve().parts())
    smart_uv(hand_obj)
    export("SM_Hand", [hand_obj])


# --------------------------------------------------------------------------
# The steamer: 45 m, bow along +X, origin on the waterline amidships.
HALF_BEAM = 4.1
# Levels of the hull from the keel to the deck: breadth, stern end, stem, fineness.
LEVELS = [(0.00, -17.0, 19.4, 1.35), (0.66, -17.8, 20.0, 1.45), (0.90, -18.8, 20.7, 1.6),
          (0.965, -20.4, 21.3, 1.75), (0.992, -21.6, 21.9, 2.0), (1.0, -22.3, 22.5, 2.3)]


def sheer(x):
    """Height of the main deck: low amidships, lifting to the bow and a little to the stern."""
    return 2.0 + 1.5 * max(0.0, x / 22.5) ** 2 + 0.8 * max(0.0, -x / 22.5) ** 2


def fullness(t, level):
    """Share of the beam at station t (0 stern, 1 stem)."""
    breadth, _, _, power = LEVELS[level]
    if t > 0.60:
        return breadth * max(0.0, 1.0 - ((t - 0.60) / 0.40) ** power)
    if t < 0.24:
        q = (0.24 - t) / 0.24
        round_stern = max(0.0, 1.0 - q ** power) ** (0.5 if level >= 4 else 0.85)
        return breadth * round_stern
    return breadth


def half_deck(x):
    _, stern, stem, _ = LEVELS[5]
    return HALF_BEAM * fullness(min(1.0, max(0.0, (x - stern) / (stem - stern))), 5)


def surface_strip(name, mat_name, first, second, outward, smooth=True):
    """Quads between two rows of points, wound to face `outward`."""
    verts = [Vector(p) for p in first] + [Vector(p) for p in second]
    n = len(first)
    faces = []
    for i in range(n - 1):
        quad = [i, i + 1, n + i + 1, n + i]
        unique = []
        for k in quad:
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
    return mesh_object(name, mat_name, verts, faces, smooth=smooth)


def hull_parts():
    parts = []
    count = 44
    stations = [0.45 * (i / count) + 0.55 * (0.5 - 0.5 * math.cos(math.pi * i / count)) for i in range(count + 1)]

    def row(level, side):
        _, stern, stem, _ = LEVELS[level]
        points = []
        for t in stations:
            x = stern + t * (stem - stern)
            z = (-2.0, -1.85, -1.15, 0.0, sheer(x) * 0.55, sheer(x))[level]
            points.append((x, side * HALF_BEAM * fullness(t, level), z))
        return points

    for side in (-1, 1):
        for level in range(5):
            parts.append(surface_strip("hull", "ShipHull", row(level, side), row(level + 1, side),
                                       (0, side, -0.6 if level < 2 else 0.05)))
    parts.append(surface_strip("deck", "ShipDeck", row(5, -1), row(5, 1), (0, 0, 1), smooth=False))
    return parts


# Along the deck: from, to, whether it is a raised "island", and its height.
STRAKES = [(-22.3, -14.5, True, 1.9), (-14.5, -6.5, False, 1.05), (-6.5, 5.0, True, 2.15),
           (5.0, 14.0, False, 1.05), (14.0, 22.5, True, 1.9)]


def strake_parts():
    """Poop, bridge island and forecastle, with bulwarks round the two well decks."""
    parts = []
    for start, end, raised, height in STRAKES:
        n = 14
        if end >= 22.4 or start <= -22.2:
            xs = [start + (end - start) * (0.5 - 0.5 * math.cos(math.pi * i / n)) for i in range(n + 1)]
        else:
            xs = [start + (end - start) * i / n for i in range(n + 1)]
        for side in (-1, 1):
            foot = [(x, side * half_deck(x), sheer(x)) for x in xs]
            head = [(x, side * half_deck(x), sheer(x) + height) for x in xs]
            parts.append(surface_strip("side", "ShipHull", foot, head, (0, side, 0)))
            if not raised:
                inner_head = [(x, side * max(0.0, half_deck(x) - 0.18), sheer(x) + height) for x in xs]
                inner_foot = [(x, side * max(0.0, half_deck(x) - 0.18), sheer(x)) for x in xs]
                parts.append(surface_strip("cap", "ShipDeck", head, inner_head, (0, 0, 1), smooth=False))
                parts.append(surface_strip("inner", "ShipWhite", inner_foot, inner_head, (0, -side, 0)))
        if raised:
            parts.append(surface_strip("top", "ShipDeck",
                                       [(x, -half_deck(x), sheer(x) + height) for x in xs],
                                       [(x, half_deck(x), sheer(x) + height) for x in xs], (0, 0, 1), smooth=False))
            for x, facing in ((start, -1), (end, 1)):
                if -22.2 < x < 22.4:
                    w = half_deck(x)
                    parts.append(surface_strip("bulkhead", "ShipWhite",
                                               [(x, -w, sheer(x)), (x, w, sheer(x))],
                                               [(x, -w, sheer(x) + height), (x, w, sheer(x) + height)],
                                               (facing, 0, 0), smooth=False))
        # A rubbing strake just under the rail picks out the sheer.
        for side in (-1, 1):
            parts.append(tube("rubbing", "ShipHull",
                              [(x, side * (half_deck(x) + 0.02), sheer(x) + 0.02) for x in xs], 0.09, 3))
    return parts


def porthole(position, normal, radius=0.2, sides=8):
    n = Vector(normal).normalized()
    across = n.orthogonal().normalized()
    up = n.cross(across)
    centre = Vector(position) + n * 0.035
    ring = [centre + (across * math.cos(i / sides * math.tau) + up * math.sin(i / sides * math.tau)) * radius
            for i in range(sides)]
    return mesh_object("porthole", "ShipLights", ring, [tuple(range(sides))])


def window(position, normal, width, height):
    n = Vector(normal).normalized()
    across = Vector((0, 0, 1)).cross(n).normalized() * width / 2
    up = Vector((0, 0, height / 2))
    c = Vector(position) + n * 0.03
    return mesh_object("window", "ShipLights", [c - across - up, c + across - up, c + across + up, c - across + up],
                       [(0, 1, 2, 3)])


def hull_porthole(x, side, z):
    slope = (half_deck(x + 0.3) - half_deck(x - 0.3)) / 0.6
    return porthole((x, side * half_deck(x), z), (-slope, side, 0), 0.21)


def lamp(position, radius=0.2):
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=1, radius=radius)
    bmesh.ops.translate(bm, vec=Vector(position), verts=bm.verts)
    obj = new_object("lamp", bm, "ShipLights")
    box_uv(obj)
    return obj


def railing(points, height=1.05, spacing=1.5):
    parts = []
    points = [Vector(p) for p in points]
    up = Vector((0, 0, height))
    for a, b in zip(points, points[1:]):
        steps = max(1, round((b - a).length / spacing))
        for i in range(steps):
            foot = a.lerp(b, i / steps)
            parts.append(tube("stanchion", "ShipWhite", [foot, foot + up], 0.035, 3, caps=False))
        for level in (1.0, 0.55):
            parts.append(tube("rail", "ShipWhite", [a + up * level, b + up * level], 0.035, 3, caps=False))
    end = points[-1]
    parts.append(tube("stanchion", "ShipWhite", [end, end + up], 0.035, 3, caps=False))
    return parts


def lifeboat(centre, length=4.6, beam=1.5, depth=0.85):
    parts = []
    n = 10
    centre = Vector(centre)
    rows = []
    for angle in (-90, -55, -15, 0, 15, 55, 90):
        a = math.radians(angle)
        points = []
        for i in range(n + 1):
            t = i / n * 2 - 1
            taper = max(0.0, 1 - abs(t) ** 2.4)
            lift = 0.18 * t * t
            points.append(centre + Vector((t * length / 2, math.sin(a) * beam / 2 * taper,
                                           lift - math.cos(a) * depth * (0.35 + 0.65 * taper))))
        rows.append(points)
    for k in range(len(rows) - 1):
        out = (0, -1 if k < 3 else 1, -0.7)
        parts.append(surface_strip("boat", "ShipWhite", rows[k], rows[k + 1], out))
    ridge = [centre + Vector(((i / n * 2 - 1) * length / 2, 0, 0.22 + 0.18 * (i / n * 2 - 1) ** 2)) for i in range(n + 1)]
    for k in (0, -1):
        parts.append(surface_strip("cover", "ShipDeck", rows[k], ridge, (0, 0, 1)))
    return parts


def ventilator(x, y, z, height=1.5, radius=0.28):
    path = [(x, y, z), (x, y, z + height), (x + 0.12, y, z + height + 0.28), (x + 0.45, y, z + height + 0.38)]
    stem = tube("vent", "ShipWhite", path, [radius * 0.75, radius * 0.75, radius, radius * 1.5], 8, caps=False)
    mouth = revolve("vent_mouth", "ShipFunnel", [(radius * 1.42, 0.0), (radius * 0.2, 0.05)], 8,
                    (x + 0.40, y, z + height + 0.365), (1, 0, 0.2))
    return [stem, mouth]


def mast(x, top, yard):
    parts = []
    base = sheer(x)
    parts.append(revolve("mast", "ShipDeck", [(0.30, 0.0), (0.22, (top - base) * 0.55), (0.10, top - base)], 8,
                         (x, 0, base)))
    parts.append(rod("yard", "ShipDeck", (x, -yard, top - 3.4), (x, yard, top - 3.4), 0.07, 5))
    parts.append(rod("topmast", "ShipHull", (x, 0, top - 0.2), (x, 0, top + 1.6), 0.06, 5))
    return parts


def stay(a, b, radius=0.035):
    return tube("rigging", "ShipHull", [a, b], radius, 3, caps=False, smooth=False)


def steamer():
    reset()
    parts = hull_parts() + strake_parts()
    poop = lambda x: sheer(x) + 1.9
    bridge = sheer(0.0) + 2.15

    # Accommodation on the bridge island, then the boat deck and wheelhouse.
    parts.append(block("house", "ShipWhite", (8.4, 5.4, 2.3), (-1.55, 0, bridge + 1.1), bevel=0.06, segments=1))
    boat_deck = bridge + 2.32
    parts.append(block("boatdeck", "ShipDeck", (9.8, 7.2, 0.16), (-1.5, 0, boat_deck), bevel=0.03, segments=1))
    parts.append(block("wings", "ShipDeck", (1.5, 9.0, 0.14), (2.45, 0, boat_deck + 0.01), bevel=0.02, segments=1))
    parts.append(block("wheelhouse", "ShipWhite", (2.7, 4.4, 2.15), (1.55, 0, boat_deck + 1.12), bevel=0.06, segments=1))
    parts.append(block("wheelroof", "ShipWhite", (3.3, 4.9, 0.16), (1.65, 0, boat_deck + 2.27), bevel=0.05, segments=1))
    for i in range(6):
        parts.append(window((2.9, -1.75 + i * 0.7, boat_deck + 1.5), (1, 0, 0), 0.5, 0.58))
    for side in (-1, 1):
        for x in (0.8, 1.55, 2.3):
            parts.append(window((x, side * 2.2, boat_deck + 1.5), (0, side, 0), 0.48, 0.55))
        for i in range(7):
            parts.append(window((-4.9 + i * 1.12, side * 2.7, bridge + 1.35), (0, side, 0), 0.42, 0.55))
        # Wing screens and side lights.
        parts.append(block("screen", "ShipWhite", (1.5, 0.08, 0.95), (2.45, side * 4.46, boat_deck + 0.55), bevel=0.0))
        parts.append(block("screen_front", "ShipWhite", (0.08, 2.3, 0.95), (3.2, side * 3.35, boat_deck + 0.55), bevel=0.0))
        parts.append(lamp((2.8, side * 4.66, boat_deck + 0.85), 0.2))
        parts += railing([(1.6, side * 3.55, boat_deck + 0.08), (-6.35, side * 3.55, boat_deck + 0.08)])
        parts += lifeboat((-3.7, side * 3.05, boat_deck + 1.55))
        for x in (-5.2, -2.2):
            parts.append(tube("davit", "ShipHull", [(x, side * 2.55, boat_deck), (x, side * 2.6, boat_deck + 1.9),
                                                    (x, side * 2.85, boat_deck + 2.15),
                                                    (x, side * 3.1, boat_deck + 2.0)], 0.07, 4))
    for y in (-1.4, 0.0, 1.4):
        parts.append(window((2.65, y, bridge + 1.35), (1, 0, 0), 0.5, 0.55))
    parts.append(window((-5.75, 1.2, bridge + 1.0), (-1, 0, 0), 0.6, 1.1))
    parts += railing([(-6.35, -3.55, boat_deck + 0.08), (-6.35, 3.55, boat_deck + 0.08)])

    # Funnel, raked aft, with a black top.
    rake = Vector((-0.11, 0, 1)).normalized()
    foot = Vector((-1.7, 0, boat_deck))
    parts.append(revolve("casing", "ShipWhite", [(1.55, 0.0), (1.5, 0.55)], 20, foot, (0, 0, 1), squash=0.85))
    parts.append(revolve("funnel", "ShipFunnel", [(1.15, 0.3), (1.12, 4.2)], 22, foot, rake, squash=0.86))
    parts.append(revolve("funnel_top", "ShipHull", [(1.17, 4.18), (1.17, 5.05), (1.22, 5.07), (1.22, 5.18),
                                                    (0.95, 5.2)], 22, foot, rake, squash=0.86))
    parts.append(rod("steam_pipe", "ShipHull", foot + Vector((1.3, 0, 0)), foot + rake * 5.5 + Vector((1.25, 0, 0)),
                     0.09, 5))
    for x, y in ((-0.4, 2.0), (-0.4, -2.0), (-5.6, 1.3), (-5.6, -1.3)):
        parts += ventilator(x, y, boat_deck)

    # Cargo hatches, winches, masts and booms.
    for x in (7.7, -8.9):
        parts.append(block("coaming", "ShipHull", (3.9, 4.0, 0.75), (x, 0, sheer(x) + 0.37), bevel=0.05, segments=1))
        parts.append(block("tarpaulin", "ShipDeck", (4.05, 4.15, 0.2), (x, 0, sheer(x) + 0.82), bevel=0.07, segments=1))
    for x in (11.1, -12.2):
        for y in (-0.9, 0.9):
            parts.append(block("winch", "ShipHull", (0.8, 0.6, 0.6), (x, y, sheer(x) + 0.3), bevel=0.04, segments=1))
            parts.append(rod("drum", "ShipHull", (x, y - 0.55, sheer(x) + 0.55), (x, y + 0.55, sheer(x) + 0.55), 0.2, 8))
    fore_top, main_top = 17.5, 15.8
    parts += mast(11.9, fore_top, 2.3)
    parts += mast(-13.0, main_top, 2.0)
    for mast_x, top, tip_x, tip_z, side in ((11.9, fore_top, 5.9, 8.6, 0.35), (-13.0, main_top, -7.4, 8.0, -0.35)):
        heel = Vector((mast_x + (0.35 if tip_x > mast_x else -0.35), 0, sheer(mast_x) + 1.4))
        tip = Vector((tip_x, side, tip_z))
        parts.append(rod("boom", "ShipDeck", heel, tip, 0.14, 6))
        parts.append(stay(tip, (mast_x, 0, top - 3.6)))
        parts.append(stay(tip, (tip_x, side, tip_z - 2.6), 0.025))
        parts.append(block("hook", "ShipHull", (0.22, 0.22, 0.3), (tip_x, side, tip_z - 2.7), bevel=0.0))

    bow = (22.4, 0, sheer(22.4) + 1.9)
    stern = (-22.0, 0, sheer(-22.0) + 1.9)
    parts.append(stay((11.9, 0, fore_top), bow))
    parts.append(stay((11.9, 0, fore_top + 1.5), (-13.0, 0, main_top + 1.5)))
    parts.append(stay((-13.0, 0, main_top), stern))
    for mast_x, top in ((11.9, fore_top), (-13.0, main_top)):
        for side in (-1, 1):
            for lean in (-2.0, -0.9, 0.2):
                x = mast_x + lean
                parts.append(stay((mast_x, side * 0.1, top - 1.0), (x, side * half_deck(x), sheer(x) + 1.05), 0.028))
    parts.append(stay((-1.7 - 0.5, 0, boat_deck + 4.9), (-6.0, 3.4, boat_deck), 0.022))
    parts.append(stay((-1.7 - 0.5, 0, boat_deck + 4.9), (-6.0, -3.4, boat_deck), 0.022))

    # Poop house, forecastle fittings and the rails round both ends.
    parts.append(block("poop_house", "ShipWhite", (3.4, 3.8, 1.9), (-18.2, 0, poop(-18.2) + 0.9), bevel=0.06, segments=1))
    parts.append(block("poop_roof", "ShipDeck", (3.8, 4.2, 0.14), (-18.2, 0, poop(-18.2) + 1.92), bevel=0.03, segments=1))
    for side in (-1, 1):
        for x in (-19.2, -17.4):
            parts.append(porthole((x, side * 1.9, poop(x) + 1.2), (0, side, 0), 0.2))
    parts.append(window((-16.5, -0.7, poop(-16.5) + 0.85), (1, 0, 0), 0.55, 1.2))
    for side in (-1, 1):
        for xs in ((-21.9, -21.0, -19.5, -17.0, -14.6), (14.1, 16.5, 19.0, 21.0, 22.2)):
            parts += railing([(x, side * max(0.06, half_deck(x) - 0.08), sheer(x) + 1.9) for x in xs])
    parts += railing([(-14.6, -3.4, sheer(-14.6) + 1.9), (-14.6, 3.4, sheer(-14.6) + 1.9)])
    parts += railing([(14.1, -3.6, sheer(14.1) + 1.9), (14.1, 3.6, sheer(14.1) + 1.9)])
    parts.append(block("windlass", "ShipHull", (0.9, 2.0, 0.65), (19.0, 0, sheer(19.0) + 2.2), bevel=0.08, segments=1))
    for side in (-1, 1):
        parts += ventilator(15.6, side * 1.6, sheer(15.6) + 1.9, 1.0, 0.22)
        # Anchors hang below the hawse pipes.
        x = 19.8
        y = side * (half_deck(x) + 0.12)
        parts.append(rod("shank", "ShipHull", (x, y, sheer(x) + 0.9), (x, y, sheer(x) - 0.5), 0.1, 5))
        parts.append(tube("arms", "ShipHull", [(x - 0.55, y, sheer(x) - 0.15), (x, y, sheer(x) - 0.55),
                                               (x + 0.55, y, sheer(x) - 0.15)], 0.1, 5))
    parts.append(rod("rudder", "ShipHull", (-19.2, 0, -1.9), (-19.8, 0, 0.1), 0.16, 5))
    parts.append(rod("ensign_staff", "ShipDeck", stern, (-23.0, 0, stern[2] + 2.6), 0.07, 5))

    # Portholes along the three islands and a short row low amidships.
    for side in (-1, 1):
        for i in range(9):
            x = -5.6 + i * 1.22
            parts.append(hull_porthole(x, side, sheer(x) + 1.15))
        for x in (-20.2, -18.9, -17.6, -16.3):
            parts.append(hull_porthole(x, side, sheer(x) + 0.95))
        for x in (15.4, 16.7, 18.0):
            parts.append(hull_porthole(x, side, sheer(x) + 0.95))
        for x in (-4.2, -2.6, -1.0, 2.2, 3.8):
            parts.append(porthole((x, side * HALF_BEAM * 0.995, 1.05), (0, side, 0), 0.19))

    # Lamps: two mastheads, the stern, and working lights on posts over the wells.
    parts.append(lamp((12.2, 0, fore_top - 2.2), 0.24))
    parts.append(lamp((-12.7, 0, main_top - 0.6), 0.24))
    for x, y, foot_z, height, size in ((-22.1, 0.9, stern[2], 1.45, 0.2), (4.7, 0.0, bridge, 2.0, 0.17),
                                       (-6.25, -1.9, bridge, 2.0, 0.17)):
        parts.append(rod("lamp_post", "ShipHull", (x, y, foot_z - 0.1), (x, y, foot_z + height), 0.055, 4))
        parts.append(lamp((x, y, foot_z + height + size * 0.8), size))

    ship = join("SM_Steamer", parts)
    export("SM_Steamer", [ship])


# --------------------------------------------------------------------------
# The breaker box: 45 x 60 cm, origin at the centre of its back, face along +X.
def bolt(x, y, z, radius=0.008, axis=(1, 0, 0)):
    return revolve("bolt", "Metal", [(radius, 0.0), (radius, radius * 0.55), (radius * 0.55, radius * 0.8)], 6,
                   (x, y, z), axis, smooth=False)


def plate(name, mat_name, size, location, rotation=None, bevel=0.002):
    """A small part: one bevel segment is all it can show."""
    return block(name, mat_name, size, location, rotation, bevel=bevel, segments=1)


def fusebox():
    reset()
    parts = []
    parts.append(block("case", "Metal", (0.138, 0.41, 0.552), (0.069, 0, 0), bevel=0.014))
    # Lugs that bolt it to the wall.
    for y in (-0.19, 0.19):
        for z in (-0.285, 0.285):
            parts.append(block("lug", "Metal", (0.012, 0.062, 0.052), (0.006, y * 1.055, z * 0.97), bevel=0.01))
            parts.append(bolt(0.012, y * 1.09, z * 1.0, 0.009))
    # A drip hood over the door.
    parts.append(plate("hood", "Metal", (0.180, 0.448, 0.008), (0.088, 0, 0.289),
                       Matrix.Rotation(math.radians(7), 3, "Y"), bevel=0.003))
    parts.append(plate("hood_lip", "Metal", (0.006, 0.448, 0.022), (0.178, 0, 0.268)))

    # Door frame standing proud of the case, with the door set inside it.
    for y in (-0.184, 0.184):
        parts.append(block("frame_side", "Metal", (0.024, 0.024, 0.524), (0.148, y, 0), bevel=0.005))
    for z in (-0.250, 0.250):
        parts.append(block("frame_rail", "Metal", (0.024, 0.344, 0.024), (0.148, 0, z), bevel=0.005))
    parts.append(block("door", "Metal", (0.016, 0.336, 0.468), (0.144, 0, 0), bevel=0.006))
    face = 0.152
    for y in (-0.184, 0.184):
        for z in (-0.25, 0.0, 0.25):
            parts.append(bolt(0.160, y, z, 0.0065))
    # Hinges on the left as you face it, a turn latch on the right.
    for z in (-0.155, 0.155):
        parts.append(rod("barrel", "Metal", (0.164, -0.199, z - 0.042), (0.164, -0.199, z + 0.042), 0.0105, 10, smooth=False))
        parts.append(rod("pin", "Metal", (0.164, -0.199, z - 0.052), (0.164, -0.199, z + 0.052), 0.0048, 6))
        parts.append(plate("leaf", "Metal", (0.006, 0.040, 0.066), (0.162, -0.178, z)))
    parts.append(revolve("latch", "Metal", [(0.020, 0.0), (0.019, 0.010), (0.012, 0.014)], 14, (face, 0.142, 0.0), (1, 0, 0)))
    parts.append(plate("latch_bar", "Metal", (0.012, 0.012, 0.050), (face + 0.019, 0.142, 0.0),
                       Matrix.Rotation(math.radians(18), 3, "X"), bevel=0.004))

    # Two indicator lamps in knurled bezels, with a name plate under them.
    for y in (-0.078, 0.078):
        centre = (face, y, 0.178)
        parts.append(revolve("bezel", "Metal", [(0.033, 0.0), (0.033, 0.012), (0.028, 0.018), (0.023, 0.018)], 18,
                             centre, (1, 0, 0)))
        parts.append(revolve("lens", "FuseLamp", [(0.022, 0.012), (0.022, 0.022), (0.019, 0.030), (0.012, 0.036),
                                                  (0.004, 0.038)], 18, centre, (1, 0, 0)))
        parts.append(plate("label", "Metal", (0.004, 0.060, 0.020), (face + 0.001, y, 0.128), bevel=0.001))
    parts.append(plate("nameplate", "Metal", (0.005, 0.052, 0.034), (face + 0.001, 0, 0.215), bevel=0.0015))

    # The knife switch: insulating board, jaws above, hinges below, blades pulled open.
    parts.append(block("board", "Cable", (0.012, 0.208, 0.280), (face + 0.004, 0, -0.065), bevel=0.004))
    for y in (-0.088, 0.088):
        for z in (-0.188, 0.058):
            parts.append(bolt(face + 0.010, y, z, 0.0065))
    pivot_x, pivot_z = face + 0.030, -0.150
    lean = math.radians(24)
    along = Vector((math.sin(lean), 0, math.cos(lean)))
    blade_turn = Matrix.Rotation(lean, 3, "Y")
    for y in (-0.052, 0.052):
        parts.append(plate("hinge_foot", "Metal", (0.010, 0.040, 0.046), (face + 0.015, y, pivot_z)))
        for gap in (-0.0095, 0.0095):
            parts.append(plate("hinge_cheek", "Metal", (0.030, 0.006, 0.030), (face + 0.028, y + gap, pivot_z)))
            parts.append(plate("jaw", "Metal", (0.040, 0.006, 0.036), (face + 0.030, y + gap, 0.020)))
        parts.append(rod("hinge_pin", "Metal", (pivot_x, y - 0.019, pivot_z), (pivot_x, y + 0.019, pivot_z), 0.0065, 8))
        parts.append(plate("jaw_foot", "Metal", (0.010, 0.040, 0.050), (face + 0.015, y, 0.020)))
        middle = Vector((pivot_x, y, pivot_z)) + along * 0.097
        parts.append(plate("blade", "Metal", (0.020, 0.0085, 0.214), middle, blade_turn))
    top = Vector((pivot_x, 0, pivot_z)) + along * 0.196
    parts.append(rod("crossbar", "Cable", top + Vector((0, -0.075, 0)), top + Vector((0, 0.075, 0)), 0.014, 12))
    for y in (-0.052, 0.052):
        parts.append(revolve("nut", "Metal", [(0.011, 0.0), (0.011, 0.008)], 6, top + Vector((0, y * 1.38, 0)),
                             (0, 1 if y > 0 else -1, 0), smooth=False))
    parts.append(rod("stem", "Metal", top, top + along * 0.040, 0.009, 10))
    parts.append(revolve("grip", "Cable", [(0.012, 0.0), (0.020, 0.008), (0.016, 0.024), (0.0185, 0.062),
                                           (0.022, 0.078), (0.015, 0.090)], 16, top + along * 0.032, along))
    # Leads leave the jaws and dive back through the door.
    for y in (-0.052, 0.052):
        parts.append(tube("lead_in", "Cable", smooth_path([(face + 0.020, y, 0.038), (face + 0.021, y, 0.060),
                                                           (face + 0.015, y, 0.076), (face - 0.002, y, 0.082)], 3),
                          0.0072, 8))

    # Conduits drop out of the bottom, clipped to the wall; one doubles back into it.
    runs = [(-0.115, 0.023, [(0.068, -0.115, -0.27), (0.068, -0.115, -0.50), (0.068, -0.115, -0.74),
                             (0.062, -0.115, -0.93)]),
            (0.002, 0.016, [(0.074, 0.002, -0.27), (0.072, 0.002, -0.42), (0.052, 0.004, -0.54),
                            (0.030, 0.006, -0.62), (0.022, 0.008, -0.74), (0.022, 0.008, -0.93)]),
            (0.112, 0.020, [(0.066, 0.112, -0.27), (0.066, 0.112, -0.43), (0.063, 0.118, -0.52),
                            (0.045, 0.132, -0.575), (0.016, 0.140, -0.595), (0.0, 0.140, -0.595)])]
    for y, radius, path in runs:
        parts.append(tube("conduit", "Cable", smooth_path(path, 5), radius, 10))
        x = path[0][0]
        parts.append(revolve("gland", "Metal", [(radius * 1.55, 0.0), (radius * 1.55, 0.026)], 6, (x, y, -0.30),
                             smooth=False))
        parts.append(revolve("collar", "Metal", [(radius * 1.22, 0.0), (radius * 1.22, 0.022), (radius * 1.05, 0.028)],
                             12, (x, y, -0.328)))
    for y, radius, x, z in ((-0.115, 0.023, 0.068, -0.66), (0.002, 0.016, 0.022, -0.82),
                            (-0.115, 0.023, 0.063, -0.88)):
        arc = [(x + math.cos(a) * (radius + 0.004), y + math.sin(a) * (radius + 0.004), z)
               for a in (math.radians(d) for d in (-100, -60, -20, 20, 60, 100))]
        path = [(0.004, y - radius - 0.004, z)] + arc + [(0.004, y + radius + 0.004, z)]
        parts.append(tube("clip", "Metal", path, 0.0045, 6))
        for side in (-1, 1):
            parts.append(plate("clip_foot", "Metal", (0.006, 0.026, 0.024), (0.003, y + side * (radius + 0.016), z),
                               bevel=0.001))
            parts.append(bolt(0.006, y + side * (radius + 0.018), z, 0.005))
    # A slack lead from the side of the case down to the first conduit.
    lead = [(0.075, -0.202, -0.185), (0.078, -0.232, -0.215), (0.080, -0.228, -0.33), (0.074, -0.180, -0.45),
            (0.068, -0.133, -0.52)]
    parts.append(tube("lead", "Cable", smooth_path(lead, 6), 0.0075, 7))
    parts.append(revolve("lead_gland", "Metal", [(0.013, 0.0), (0.013, 0.014)], 6, (0.075, -0.204, -0.185),
                         (0, -1, -0.3), smooth=False))

    box = join("SM_FuseBox", parts)
    export("SM_FuseBox", [box])


# --------------------------------------------------------------------------
# The flare pistol in the keeper's left hand: barrel along +X, origin at the top
# of the grip. The thumb lies on -Y, which Unreal turns to the player's side.
def grip_x(z):
    return -0.045 + (z + 0.028) * 0.32


def flare_gun():
    reset()
    parts = [revolve("barrel", "FlareBody", [(0.021, 0.0), (0.021, 0.128), (0.0245, 0.134), (0.0245, 0.152),
                                              (0.0165, 0.153), (0.0165, 0.09)], 20, (0.02, 0, 0.046), (1, 0, 0))]
    parts.append(block("frame", "FlareBody", (0.085, 0.032, 0.045), (-0.005, 0, 0.039), bevel=0.008))
    parts.append(block("hinge", "Metal", (0.016, 0.038, 0.016), (0.028, 0, 0.026), bevel=0.004))
    parts.append(block("hammer", "Metal", (0.013, 0.012, 0.032), (-0.05, 0, 0.068),
                       Matrix.Rotation(math.radians(-28), 3, "Y"), bevel=0.004))
    parts.append(block("sight", "Metal", (0.008, 0.004, 0.009), (0.162, 0, 0.073), bevel=0.001))
    lean = Matrix.Rotation(math.radians(18), 3, "Y")
    parts.append(block("grip", "Wood", (0.036, 0.03, 0.108), (-0.045, 0, -0.03), lean, bevel=0.01))
    parts.append(tube("guard", "Metal", smooth_path([(0.036, 0, 0.018), (0.035, 0, -0.003), (0.019, 0, -0.014),
                                                     (-0.002, 0, -0.012), (-0.018, 0, 0.0)], 4), 0.0028, 8))
    parts.append(rod("trigger", "Metal", (0.013, 0, 0.018), (0.006, 0, -0.003), 0.0032, 8))

    # A gloved left hand closed round the grip.
    parts.append(block("palm", "Glove", (0.044, 0.056, 0.088), (-0.071, 0.002, -0.032), lean, bevel=0.019, segments=3))
    for index, radius in enumerate((0.0108, 0.0101, 0.0091)):
        z = -0.019 - index * 0.022
        x = grip_x(z)
        parts.append(tube("finger", "Glove", smooth_path(
            [(x - 0.02, 0.024, z), (x + 0.012, 0.026, z), (x + 0.028, 0.008, z - 0.002),
             (x + 0.024, -0.015, z - 0.004), (x + 0.004, -0.025, z - 0.005)], 5), radius, 10))
    parts.append(tube("index", "Glove", smooth_path(
        [(-0.062, 0.022, 0.004), (-0.025, 0.026, 0.008), (0.002, 0.018, 0.006), (0.012, 0.004, 0.003)], 5), 0.0098, 10))
    parts.append(tube("thumb", "Glove", smooth_path(
        [(-0.074, -0.026, -0.012), (-0.05, -0.031, 0.014), (-0.022, -0.026, 0.028), (-0.004, -0.021, 0.033)], 5), 0.0115, 10))
    parts.append(tube("wrist", "Glove", [(-0.082, 0.002, -0.045), (-0.132, 0.008, -0.078)], 0.031, 16))
    parts.append(tube("cuff", "SleeveTrim", [(-0.124, 0.007, -0.073), (-0.152, 0.011, -0.091)], 0.044, 18))
    parts.append(tube("sleeve", "Sleeve", smooth_path(
        [(-0.147, 0.01, -0.088), (-0.235, 0.028, -0.14), (-0.37, 0.07, -0.205)], 6), 0.048, 18))

    gun = join("SM_FlareGun", parts)
    smart_uv(gun)
    export("SM_FlareGun", [gun])


hand()
steamer()
fusebox()
flare_gun()
print("PROPS DONE")
