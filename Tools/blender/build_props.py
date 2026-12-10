"""Poses the keeper's gloved hands round the torch and the flare pistol, and models
the distant steamer and the breaker box.

    blender --background --python-exit-code 1 --python Tools/blender/build_props.py -- <output folder> [piece ...]

The pieces are torch, hand, steamer, fusebox and flare_gun; none named means all.
The hands are posed from the CC0 files in sources/ (see sources/SOURCES.md), and
the torch is read from the polyhaven folder beside the output folder.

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
# The keeper's hands.
#
# Both gloves are the realistic hand from Blender Studio's CC0 base meshes (see
# sources/SOURCES.md), posed here. Each finger is closed round what it holds,
# joint by joint, so every bone keeps its true length; the mesh is skinned to
# those joints; whatever still dips into the held thing is pushed back out, as a
# soft pad would be; then the leather is given its thickness, creases and seams.
#
# Poses are worked out x forward, y left, z up. Lengths in centimetres go through CM.
SOURCES = os.path.join(os.path.dirname(os.path.abspath(__file__)), "sources")
CM = 0.01
HAND_SIZE = 0.95

# The hand at rest, in cm: x towards the fingers, y towards the thumb, z out of the
# back, wrist at the origin. Knuckle, middle joint, end joint and the middle of the
# fingertip, index to little; the thumb from its root at the wrist.
REST_JOINTS = (
    ((9.95, 3.29, 0.30), (14.16, 4.50, 0.08), (16.71, 5.11, -0.71), (18.21, 5.47, -1.17)),
    ((10.15, 1.03, 0.42), (14.92, 1.41, 0.15), (18.00, 1.73, -0.78), (19.72, 1.92, -1.30)),
    ((9.96, -1.04, 0.10), (14.63, -1.36, -0.25), (17.01, -1.29, -1.32), (18.65, -1.23, -2.07)),
    ((9.15, -3.00, -0.62), (12.87, -4.39, -1.09), (14.57, -4.84, -1.59), (15.92, -5.19, -1.99)),
    ((3.20, 2.90, -1.10), (6.83, 6.29, -1.87), (9.09, 7.54, -2.34), (10.59, 8.37, -2.66)),
)
# How thick each digit is at those joints once gloved.
THICK = ((1.28, 1.10, 0.95, 0.86), (1.32, 1.13, 0.96, 0.86), (1.26, 1.05, 0.90, 0.82),
         (1.14, 0.95, 0.84, 0.76), (1.90, 1.34, 1.20, 1.02))
# The mesh's face sets: tip, middle and base segment of each digit, and the nails.
SEGMENTS = ((3, 16, 19), (4, 15, 18), (5, 14, 17), (11, 12, 13), (21, 22, 23))
NAILS = 10
LEATHER = 0.17  # cm


def cm(x, y, z):
    return Vector((x, y, z)) * CM


def bone_length(digit, bone):
    a, b = REST_JOINTS[digit][bone], REST_JOINTS[digit][bone + 1]
    return math.dist(a, b) * HAND_SIZE


def rest_hand(left):
    data = np.load(os.path.join(SOURCES, "hand_realistic.npz"))
    verts = data["verts"].astype(np.float64) * HAND_SIZE
    faces = [[i for i in face if i >= 0] for face in data["faces"].tolist()]
    joints = [np.array(j) * HAND_SIZE for j in REST_JOINTS]
    if left:
        verts[:, 1] *= -1.0
        for chain in joints:
            chain[:, 1] *= -1.0
        faces = [face[::-1] for face in faces]
    return verts, faces, data["sets"], joints


def neighbours(count, faces):
    edges = np.array([(f[i], f[(i + 1) % len(f)]) for f in faces for i in range(len(f))])
    ends = np.concatenate([edges, edges[:, ::-1]])
    return ends, np.maximum(np.bincount(ends[:, 0], minlength=count), 1)[:, None]


def averaged(values, ends, degree):
    return np.stack([np.bincount(ends[:, 0], weights=values[ends[:, 1], i], minlength=len(values))
                     for i in range(values.shape[1])], 1) / degree


def smoothstep(low, high, value):
    t = np.clip((value - low) / (high - low), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def unit(v):
    return v / np.linalg.norm(v)


def skin_weights(verts, faces, sets, joints, side):
    """Weights for the bones: forearm, palm, then three per digit, index to thumb."""
    count = len(verts)
    member = [set() for _ in range(count)]
    for face, group in zip(faces, sets):
        for i in face:
            member[i].add(int(group))
    weights = np.zeros((count, 17))
    weights[:, 1] = 1.0

    # The nails are a face set of their own; each belongs to the nearest fingertip.
    nail = np.array([NAILS in member[i] for i in range(count)])
    reach = []
    for j in joints:
        bone = j[3] - j[2]
        t = np.clip((verts - j[2]) @ bone / (bone @ bone), 0.0, 1.0)
        reach.append(np.linalg.norm(verts - j[2] - t[:, None] * bone, axis=1))
    nail_of = np.where(nail, np.argmin(np.stack(reach), axis=0), -1)

    taken = np.zeros(count)
    best = np.full(count, 99.0)
    for digit in range(4):
        j = joints[digit]
        u1, u2 = unit(j[1] - j[0]), unit(j[2] - j[1])
        u3 = unit(j[3] - j[2])
        s1 = (verts - j[0]) @ u1
        lateral = np.linalg.norm(np.cross(verts - j[0], u1), axis=1)
        own = np.array([bool(member[i] & set(SEGMENTS[digit])) for i in range(count)]) | (nail_of == digit)
        near = (~own) & (s1 > -1.3) & (lateral < 1.7) & np.array([member[i] <= {24} for i in range(count)])
        score = np.where(own, -1.0, np.where(near, lateral, 99.0))
        mine = score < best
        best[mine] = score[mine]
        a = np.where(own, np.maximum(smoothstep(-1.2, 1.2, s1), 0.5), smoothstep(-1.2, 1.2, s1))
        b = smoothstep(-0.6, 0.6, (verts - j[1]) @ unit(u1 + u2))
        c = smoothstep(-0.45, 0.45, (verts - j[2]) @ unit(u2 + u3))
        weights[mine] = 0.0
        weights[mine, 1] = 1.0 - a[mine]
        weights[mine, 2 + digit * 3] = (a * (1 - b))[mine]
        weights[mine, 3 + digit * 3] = (a * b * (1 - c))[mine]
        weights[mine, 4 + digit * 3] = (a * b * c)[mine]
        taken[mine] = a[mine]

    j = joints[4]
    u1, u2, u3 = unit(j[1] - j[0]), unit(j[2] - j[1]), unit(j[3] - j[2])
    t = np.clip((verts - j[0]) @ (j[1] - j[0]) / ((j[1] - j[0]) @ (j[1] - j[0])), 0.0, 1.0)
    away = np.linalg.norm(verts - j[0] - t[:, None] * (j[1] - j[0]), axis=1)
    outer = np.array([bool(member[i] & set(SEGMENTS[4][:2])) for i in range(count)]) | (nail_of == 4)
    meta = smoothstep(2.9, 1.3, away) * smoothstep(-0.4, 3.0, (verts - j[0]) @ u1) * (verts[:, 1] * side > 0.6)
    meta = np.where(outer, 1.0, meta)
    mine = meta > taken
    p = smoothstep(-0.8, 0.8, (verts - j[1]) @ unit(u1 + u2))
    q = smoothstep(-0.55, 0.55, (verts - j[2]) @ unit(u2 + u3))
    weights[mine] = 0.0
    weights[mine, 1] = 1.0 - meta[mine]
    weights[mine, 14] = (meta * (1 - p))[mine]
    weights[mine, 15] = (meta * p * (1 - q))[mine]
    weights[mine, 16] = (meta * p * q)[mine]

    ends, degree = neighbours(count, faces)
    for _ in range(3):
        weights = weights * 0.45 + averaged(weights, ends, degree) * 0.55
    weights /= weights.sum(1, keepdims=True)
    forearm = smoothstep(1.8, -2.2, verts[:, 0])[:, None]
    weights *= 1.0 - forearm
    weights[:, 0] += forearm[:, 0]
    return weights


def frame_of(along, back):
    x = along.normalized()
    z = (back - x * back.dot(x)).normalized()
    return Matrix((x, z.cross(x), z)).transposed()


def dual_quaternion_skin(verts, weights, transforms):
    """Blends rigid bone transforms without letting bent joints collapse."""
    real, dual = [], []
    for turn, shift in transforms:
        q = np.array(turn.to_quaternion())
        t = np.array(shift)
        d = 0.5 * np.concatenate([[-t @ q[1:]], t * q[0] + np.cross(t, q[1:])])
        real.append(q)
        dual.append(d)
    real, dual = np.array(real), np.array(dual)
    lead = real[np.argmax(weights, 1)]
    flip = np.where(lead @ real.T < 0.0, -1.0, 1.0)
    signed = weights * flip
    r, d = signed @ real, signed @ dual
    length = np.linalg.norm(r, axis=1, keepdims=True)
    r, d = r / length, d / length
    w, v, dw, dv = r[:, :1], r[:, 1:], d[:, :1], d[:, 1:]
    turned = verts + 2.0 * np.cross(v, np.cross(v, verts) + w * verts)
    return turned + 2.0 * (w * dv - dw * v + np.cross(v, dv))


class Held:
    """The thing in the hand, as closed shells that points can be pushed out of."""

    def __init__(self, objects):
        self.shells = []
        for obj in objects:
            bm = bmesh.new()
            bm.from_mesh(obj.data)
            bm.transform(obj.matrix_world)
            bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
            bm.verts.ensure_lookup_table()
            bm.faces.ensure_lookup_table()
            seen = set()
            for start in bm.faces:
                if start.index in seen:
                    continue
                seen.add(start.index)
                stack, group = [start], []
                while stack:
                    face = stack.pop()
                    group.append(face)
                    for edge in face.edges:
                        for other in edge.link_faces:
                            if other.index not in seen:
                                seen.add(other.index)
                                stack.append(other)
                index = {}
                for face in group:
                    for v in face.verts:
                        index.setdefault(v, len(index))
                verts = [v.co.copy() for v in index]
                self.shells.append((BVHTree.FromPolygons(verts, [[index[v] for v in f.verts] for f in group]),
                                    Vector([min(c[i] for c in verts) for i in range(3)]),
                                    Vector([max(c[i] for c in verts) for i in range(3)])))
            bm.free()

    @staticmethod
    def inside(tree, point):
        votes = 0
        for direction in ((0.31, 0.89, 0.33), (-0.83, 0.19, 0.52), (0.27, -0.41, -0.87)):
            ray, origin, crossings = Vector(direction).normalized(), point.copy(), 0
            while crossings < 64:
                spot = tree.ray_cast(origin, ray)[0]
                if spot is None:
                    break
                crossings += 1
                origin = spot + ray * 1e-5
            votes += crossings % 2
        return votes >= 2

    def push(self, point, margin):
        """Where a point goes if it is inside, or closer than `margin`; None if it is clear."""
        moved = None
        for tree, low, high in self.shells:
            p = moved or point
            if any(p[i] < low[i] - margin or p[i] > high[i] + margin for i in range(3)):
                continue
            spot, normal, _, distance = tree.find_nearest(p)
            if self.inside(tree, p):
                away = (spot - p).normalized() if distance > 1e-6 else normal
                moved = spot + away * margin
            elif distance < margin:
                moved = spot + (p - spot).normalized() * margin
        return moved

    def cast(self, origin, direction):
        """The farthest surface met going out from a point inside the thing."""
        reach = 0.0
        for tree, _, _ in self.shells:
            start, travelled = origin.copy(), 0.0
            for _ in range(16):
                spot = tree.ray_cast(start, direction)[0]
                if spot is None:
                    break
                travelled += (spot - start).length
                if travelled > 0.05:
                    break
                reach = max(reach, travelled)
                start = spot + direction * 1e-5
                travelled += 1e-5
        return reach


def wrap(skin, start, along, angle, drift, bones, offsets):
    """The joints of a finger closed round something.

    `skin(along, angle, offset)` is a point `offset` off the held thing. The finger
    starts at the knuckle `start`, found at (along, angle), and closes, the angle
    falling, until each bone is spent.
    """
    points = [start]
    for bone, shift, offset in zip(bones, drift, offsets):
        along += shift
        for _ in range(1000):
            if (skin(along, angle, offset) - points[-1]).length >= bone * CM:
                break
            angle -= 0.3
        points.append(points[-1] + (skin(along, angle, offset) - points[-1]).normalized() * (bone * CM))
    return points


def reach_for(digit, start, targets):
    """A digit laid towards chosen spots, keeping its bone lengths."""
    points = [start]
    for bone, target in enumerate(targets):
        points.append(points[-1] + (target - points[-1]).normalized() * (bone_length(digit, bone) * CM))
    return points


class Grip:
    """One hand closed on one thing."""

    def __init__(self, wrist, distal, radial, arm, left=False):
        self.wrist = wrist
        self.distal = distal.normalized()               # wrist to knuckles
        self.radial = (radial - self.distal * radial.dot(self.distal)).normalized()  # towards the thumb
        self.dorsal = (self.radial.cross(self.distal) if left else self.distal.cross(self.radial)).normalized()
        self.arm = arm.normalized()     # wrist to elbow
        self.left = left
        self.side = -1.0 if left else 1.0
        self.fingers, self.thumb, self.backs = [], None, {}

    def at(self, x, y, z):
        """A point given in the hand's own rest centimetres (y towards the thumb)."""
        return self.wrist + (self.distal * x + self.radial * y + self.dorsal * z) * CM * HAND_SIZE

    def rest_point(self, digit, joint):
        return self.at(*REST_JOINTS[digit][joint])

    def add(self, joints, backs):
        """`backs` says which way the nail side of each of the three segments faces."""
        digit = len(self.fingers)
        entry = (joints, [radius * CM for radius in THICK[digit]])
        self.backs[digit] = backs
        if digit < 4:
            self.fingers.append(entry)
        else:
            self.thumb = entry

    @property
    def digits(self):
        return self.fingers + [self.thumb]

    def knuckle_outs(self):
        return [convex_side(self.wrist, joints[0], joints[1], self.dorsal) for joints, _ in self.fingers]

    def transforms(self, joints):
        """Bone transforms taking the rest hand (in cm) to this pose (in cm)."""
        rest_d, rest_r, rest_n = Vector((1, 0, 0)), Vector((0, self.side, 0)), Vector((0, 0, 1))
        palm = (Matrix((self.distal, self.radial, self.dorsal)).transposed()
                @ Matrix((rest_d, rest_r, rest_n)))
        wrist = self.wrist / CM
        arm_turn = (palm @ Vector((-1, 0, 0))).rotation_difference(self.arm).to_matrix()
        result = [(arm_turn @ palm, wrist.copy()), (palm, wrist.copy())]
        for digit, (posed, _) in enumerate(self.digits):
            rest = [Vector(p) for p in joints[digit]]
            for bone in range(3):
                # The thumb is turned on its own axis; its nail looks out to the side.
                rest_back = Vector((0, 0.80 * self.side, 0.60)) if digit == 4 else rest_n
                turn = (frame_of(posed[bone + 1] - posed[bone], self.backs[digit][bone])
                        @ frame_of(rest[bone + 1] - rest[bone], rest_back).transposed())
                result.append((turn, posed[bone] / CM - turn @ rest[bone]))
        return result


def posed_hand(grip, held):
    verts, faces, sets, joints = rest_hand(grip.left)
    # Leather has no fingernails.
    nail = np.zeros(len(verts), dtype=bool)
    for face, group in zip(faces, sets):
        if group == NAILS:
            nail[face] = True
    ends, degree = neighbours(len(verts), faces)
    for _ in range(2):
        nail[ends[nail[ends[:, 0]], 1]] = True
        verts[nail] = averaged(verts, ends, degree)[nail]
    weights = skin_weights(verts, faces, sets, joints, grip.side)
    posed = dual_quaternion_skin(verts, weights, grip.transforms(joints)) * CM

    obj = mesh_object("glove", "Glove", posed, faces, smooth=True, uv=False)
    normals = np.array([tuple(n.vector) for n in obj.data.vertex_normals])
    posed = posed + normals * LEATHER * CM
    obj.data.vertices.foreach_set("co", posed.astype(np.float32).ravel())
    obj.data.update()
    bpy.context.view_layer.objects.active = obj
    modifier = obj.modifiers.new("smoother", "SUBSURF")
    modifier.levels = modifier.render_levels = 1
    bpy.ops.object.modifier_apply(modifier=modifier.name)

    mesh = obj.data
    faces = [list(p.vertices) for p in mesh.polygons]
    verts = np.array([tuple(v.co) for v in mesh.vertices])
    ends, degree = neighbours(len(verts), faces)

    def clear(verts):
        moved = np.zeros(len(verts), dtype=bool)
        for i, v in enumerate(verts):
            spot = held.push(Vector(v), 0.0004)
            if spot is not None:
                verts[i] = spot
                moved[i] = True
        return moved

    # Press the leather flat against what it holds, and ease the edges of the dent.
    for _ in range(3):
        moved = clear(verts)
        near = moved.copy()
        near[ends[moved[ends[:, 0]], 1]] = True
        verts[near] = verts[near] * 0.4 + averaged(verts, ends, degree)[near] * 0.6
    clear(verts)
    mesh.vertices.foreach_set("co", verts.astype(np.float32).ravel())
    mesh.update()

    normals = np.array([tuple(n.vector) for n in mesh.vertex_normals])
    verts = verts + normals * glove_detail(grip, verts, normals)[:, None]
    clear(verts)
    mesh.vertices.foreach_set("co", verts.astype(np.float32).ravel())
    mesh.update()
    for polygon in mesh.polygons:
        polygon.use_smooth = True
    tree = BVHTree.FromPolygons([v.co.copy() for v in mesh.vertices], faces)
    return [obj] + glove_seams(grip, tree)


def convex_side(before, at, after, fallback):
    """The outer side of a bent joint."""
    out = -((before - at).normalized() + (after - at).normalized())
    return out.normalized() if out.length > 0.2 else fallback.copy()


def glove_detail(hand, verts, normals):
    """Creases, the knuckle guard and the grain of worn leather, as a push along the normals."""
    push = np.zeros(len(verts))
    for joints, radii in hand.digits:
        for k in (1, 2):
            joint = np.array(joints[k])
            axis = np.array(((joints[k + 1] - joints[k]).normalized() + (joints[k] - joints[k - 1]).normalized())
                            .normalized())
            outward = np.array(convex_side(joints[k - 1], joints[k], joints[k + 1], hand.dorsal))
            offset = verts - joint
            near = np.linalg.norm(offset, axis=1) < radii[k] * 1.55
            s = offset @ axis
            facing = normals @ outward
            back = np.clip((facing + 0.15) * 1.6, 0.0, 1.0)
            crease = (np.exp(-((s + 0.0002) / 0.0011) ** 2) + 0.65 * np.exp(-((s - 0.0043) / 0.0011) ** 2)
                      + 0.5 * np.exp(-((s + 0.0046) / 0.0010) ** 2))
            swell = np.exp(-((np.abs(s) - 0.0085) / 0.0035) ** 2)
            push += near * back * (-0.0006 * crease + 0.0003 * swell)
            # The fold inside the bend.
            front = np.clip((-facing - 0.1) * 1.6, 0.0, 1.0)
            push -= near * front * 0.0006 * np.exp(-(s / 0.0013) ** 2)

    # A second layer of leather over the knuckles.
    outs = hand.knuckle_outs()
    ridge = [joints[0] + out * radii[0] for (joints, radii), out in zip(hand.fingers, outs)]
    ridge = [ridge[0].lerp(ridge[1], -0.4)] + ridge + [ridge[-1].lerp(ridge[-2], -0.3)]
    nearest = np.full(len(verts), 1.0)
    for a, b in zip(ridge, ridge[1:]):
        start, ab = np.array(a), np.array(b - a)
        t = np.clip((verts - start) @ ab / max(float(ab @ ab), 1e-12), 0.0, 1.0)
        nearest = np.minimum(nearest, np.linalg.norm(verts - start - t[:, None] * ab, axis=1))
    mean_out = np.array(sum(outs, Vector()).normalized())
    push += np.clip((0.0120 - nearest) / 0.0022, 0, 1) * np.clip((normals @ mean_out) * 3.0, 0, 1) * 0.0009

    # The leather gathers where the wrist bends.
    s = (verts - np.array(hand.wrist)) @ np.array(hand.arm)
    gather = np.clip((s + 0.014) / 0.008, 0, 1) * np.clip((0.022 - s) / 0.008, 0, 1)
    wobble = np.array([mnoise.noise(Vector(v) * 55.0) for v in verts])
    push += gather * 0.0009 * np.sin(s / 0.0115 * math.tau + wobble * 5.0)

    push += wobble * 0.0003
    push += np.array([mnoise.noise(Vector(v) * 190.0) for v in verts]) * 0.00018
    return push


def stitch(name, mat_name, tree, path, radius=0.0007, lift=0.0004, closed=False, sides=4, down=None):
    """A raised seam that follows the surface under the guide points.

    With `down` the guide is dropped onto the surface along that direction, otherwise
    each point takes the nearest spot.
    """
    def nearest(p):
        spot, normal, _, _ = tree.find_nearest(p)
        return spot + normal * lift

    points = []
    for p in path:
        if down is not None:
            spot, normal, _, _ = tree.ray_cast(Vector(p), down)
            if spot is not None:
                points.append(spot + normal * lift)
                continue
        points.append(nearest(Vector(p)))
    for _ in range(2):
        count = len(points)
        smoothed = list(points)
        for i in range(count) if closed else range(1, count - 1):
            smoothed[i] = (points[(i - 1) % count] + points[i] * 2 + points[(i + 1) % count]) / 4
        points = [nearest(p) for p in smoothed]
    return tube(name, mat_name, points, radius, sides, closed=closed, uv=False)


def glove_seams(hand, tree):
    parts = []
    for digit, (joints, radii) in enumerate(hand.digits):
        path = smooth_path(joints, 7)
        # The thumb's first bone is buried in the palm; its seams start beyond the web.
        start = len(path) * 2 // 5 if digit == 4 else 4
        outs = [convex_side(joints[k - 1], joints[k], joints[k + 1], hand.dorsal) for k in (1, 2)]
        sides = [[], []]
        last = None
        for i in range(start, len(path)):
            t = i / (len(path) - 1) * 3
            k = min(int(t), 2)
            radius = radii[k] + (radii[k + 1] - radii[k]) * (t - k)
            tangent = (path[min(i + 1, len(path) - 1)] - path[i - 1]).normalized()
            out = outs[0].lerp(outs[1], min(1.0, max(0.0, t - 1.0)))
            out = (out - tangent * out.dot(tangent)).normalized()
            lateral = out.cross(tangent).normalized()
            for line, side in zip(sides, (1.0, -1.0)):
                line.append(path[i] + (out * 0.5 + lateral * 0.87 * side) * radius)
            last = (out, lateral, tangent)
        out, lateral, tangent = last
        for line, side in zip(sides, (1.0, -1.0)):
            for angle in (30, 60, 90):
                a = math.radians(angle)
                line.append(joints[3] + ((out * 0.5 + lateral * 0.87 * side) * math.cos(a)
                                         + tangent * math.sin(a)) * radii[3])
        parts.append(stitch("seam", "Glove", tree, sides[0] + list(reversed(sides[1]))[1:]))

    # The three stitched ribs on the back of the hand, and the edge of the knuckle guard.
    w, d, r, n = hand.wrist, hand.distal, hand.radial, hand.dorsal
    knuckles = [joints[0] for joints, _ in hand.fingers]
    for i, across in enumerate((0.010, -0.001, -0.012)):
        a = w + d * 0.018 + r * across + n * 0.05
        b = (knuckles[i] + knuckles[i + 1]) * 0.5 - d * 0.017 + n * 0.05
        parts.append(stitch("rib", "Glove", tree, [a.lerp(b, k / 12) for k in range(13)], radius=0.00095, down=-n))
    edge = [knuckle - d * 0.0125 + n * 0.05 for knuckle in knuckles]
    edge = [edge[0].lerp(edge[1], -0.35)] + edge + [edge[-1].lerp(edge[-2], -0.3)]
    parts.append(stitch("guard", "Glove", tree, smooth_path(edge, 6), down=-n))
    # The hem at the wrist.
    over = (n - hand.arm * n.dot(hand.arm)).normalized()
    side = hand.arm.cross(over).normalized()
    ring = [w + hand.arm * 0.006 + side * math.cos(i / 40 * math.tau) * 0.040
            + over * math.sin(i / 40 * math.tau) * 0.031 for i in range(40)]
    parts.append(stitch("hem", "Glove", tree, ring, radius=0.0015, lift=0.0005, closed=True))
    return parts


class Sleeve:
    """The oilskin sleeve as a surface of (distance from the cuff, angle from the back of the wrist)."""

    SIDES = 44
    # Creases: where, which side is deepest, how slanted, how deep, how wide.
    # Each one only bites into one side, so no two run all the way round.
    FOLDS = [(0.068, 0.5, 0.009, 0.0036, 0.0062), (0.087, 2.5, 0.022, 0.0046, 0.0070),
             (0.108, 5.5, 0.024, 0.0044, 0.0072), (0.158, 1.2, 0.046, 0.0044, 0.0095),
             (0.214, 3.9, 0.030, 0.0070, 0.0092), (0.252, 2.4, 0.040, 0.0080, 0.0105),
             (0.272, 4.9, 0.020, 0.0070, 0.0090), (0.330, 1.7, 0.052, 0.0055, 0.0120),
             (0.395, 5.1, 0.040, 0.0050, 0.0140)]

    def __init__(self, hand):
        arm, wrist = hand.arm, hand.wrist
        self.back = hand.dorsal
        # Angles run the other way round a left arm.
        self.turn = -1.0 if hand.left else 1.0
        elbow = wrist + arm * 0.255
        onward = (arm + Vector((-0.2, 0.0, -0.55))).normalized()
        self.path = smooth_path([wrist + arm * 0.014, wrist + arm * 0.13, elbow,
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
        top = (self.back - tangent * tangent.dot(self.back)).normalized()
        return a.lerp(b, t), tangent, top, tangent.cross(top)

    def radius(self, s, angle):
        base = float(np.interp(s, [0.0, 0.02, 0.055, 0.10, 0.18, 0.25, 0.30, 0.38, 0.47],
                               [0.0354, 0.0357, 0.0385, 0.0432, 0.0485, 0.0545, 0.0578, 0.0590, 0.0600]))
        if s < 0.0225:
            return base + 0.0017  # the doubled hem
        loose = min(1.0, max(0.0, (s - 0.052) / 0.03))
        fold = 0.0
        for where, side, slant, depth, width in self.FOLDS:
            x = s - where - slant * math.sin(angle - side)
            strength = 0.06 + 0.94 * max(0.0, math.cos(angle - side)) ** 1.5
            fold += depth * strength * (math.exp(-(x / width) ** 2) - 0.6 * math.exp(-((x - 1.7 * width) / width) ** 2))
        drape = 0.0026 * math.sin(3 * angle + s * 23.0) * math.sin(s * 13.0 + angle)
        lumps = (mnoise.noise(Vector((math.cos(angle) * 1.8, math.sin(angle) * 1.8, s * 19.0))) * 0.0038
                 + mnoise.noise(Vector((math.cos(angle) * 4.5, math.sin(angle) * 4.5, s * 46.0))) * 0.0014)
        return base + loose * (fold + drape + lumps)

    def point(self, s, angle, extra=0.0, radius=None):
        centre, _, top, side = self.frame(s)
        # A wrist is wider than it is thick; the sleeve rounds out further up.
        flat = float(np.interp(s, [0.0, 0.05, 0.14], [0.82, 0.85, 1.0]))
        out = top * math.cos(angle) * flat + side * math.sin(angle)
        r = self.radius(s, angle) if radius is None else radius
        # Heavy cloth hangs below the arm.
        sag = float(np.interp(s, [0.0, 0.05, 0.2, 0.3, 0.47], [0.0, 0.001, 0.009, 0.014, 0.016]))
        low = max(0.0, -out.z)
        return centre + out * (r + extra) - Vector((0, 0, sag * low))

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
        rings = [ring(0.034, 0.0292), ring(0.004, 0.0310), ring(-0.0012, 0.0343), ring(0.0, extra=-0.0008)]
        rings += [ring(s) for s in stations[1:]]
        parts = [self.loft("sleeve", "Sleeve", rings, close_end=True)]

        # Welded seams along the top and under the arm.
        for angle in (1.25, 4.35):
            path = [self.point(s, angle * self.turn, 0.0006) for s in stations[3:]]
            parts.append(tube("weld", "Sleeve", path, 0.0016, 4, uv=False))
        parts.append(tube("hemline", "SleeveTrim",
                          [self.point(0.0205, i / 44 * math.tau, 0.0002) for i in range(44)],
                          0.0009, 4, closed=True, uv=False))

        # Cuff strap, its loose tongue and the press stud.
        parts.append(self.loft("strap", "SleeveTrim", [ring(0.0285, extra=-0.001), ring(0.0295, extra=0.0022),
                                                       ring(0.0455, extra=0.0022), ring(0.0465, extra=-0.001)]))
        parts.append(self.tongue(0.15 * self.turn, 1.30 * self.turn, 0.031, 0.044))
        centre = self.point(0.0375, 0.98 * self.turn, 0.0052)
        outward = (self.point(0.0375, 0.98 * self.turn, 0.02) - centre).normalized()
        parts.append(revolve("stud", "SleeveTrim", [(0.0062, 0.0), (0.0060, 0.0020), (0.0042, 0.0031),
                                                    (0.0015, 0.0035)], 14, centre, outward))
        return parts

    def tongue(self, start, end, near, far):
        steps = 12
        verts, faces = [], []
        for i in range(steps + 1):
            t = i / steps
            angle = start + (end - start) * t
            pinch = 0.0042 * max(0.0, (t - 0.75) / 0.25) ** 2  # rounded end
            lift = 0.0048 + 0.0014 * t * t
            for s, extra in ((near + pinch, 0.002), (near + pinch + 0.001, lift),
                             (far - pinch - 0.001, lift), (far - pinch, 0.002)):
                verts.append(self.point(s, angle, extra))
        for i in range(steps):
            for k in range(3):
                a, b = i * 4 + k, (i + 1) * 4 + k
                face = (a, b, b + 1, a + 1)
                faces.append(face if end > start else tuple(reversed(face)))
        faces.append((0, 1, 2, 3))
        faces.append(tuple(steps * 4 + k for k in (3, 2, 1, 0)))
        return mesh_object("tongue", "SleeveTrim", verts, faces, uv=False)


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


def imported(operator, path):
    """The meshes an importer adds, with their placement baked in."""
    before = set(bpy.data.objects)
    operator(filepath=path)
    new = [o for o in bpy.data.objects if o not in before]
    bpy.context.view_layer.update()
    meshes = [(o, o.matrix_world.copy()) for o in new if o.type == "MESH"]
    for obj, world in meshes:
        obj.parent = None
        obj.data.transform(world)
        obj.matrix_world = Matrix.Identity(4)
    for obj in new:
        if obj.type != "MESH":
            bpy.data.objects.remove(obj)
    return [obj for obj, _ in meshes]


# --------------------------------------------------------------------------
# The keeper's torch is Poly Haven's CC0 "small_plastic_torch". In the scan's own
# space the lens looks down -y, so the player's right is -x; the hand is exported
# in that space too, and the game turns both to look ahead.
TORCH_SCAN = os.path.join(os.path.dirname(OUT), "polyhaven", "models", "small_plastic_torch",
                          "small_plastic_torch.gltf")
TORCH_RADIUS = 2.03  # of the barrel, cm
TORCH_ROLL = 38.0    # how far torch and fist are turned over to the player's right
TO_AHEAD = Matrix.Rotation(math.radians(90), 4, "Z")  # scan space to x forward


def load_torch():
    """The scanned torch, x forward and turned for the fist, without its wrist cord."""
    if not os.path.exists(TORCH_SCAN):
        raise RuntimeError("Missing %s: run Tools/fetch_assets.py with small_plastic_torch listed" % TORCH_SCAN)
    obj = imported(bpy.ops.import_scene.gltf, TORCH_SCAN)[0]

    # Faces that share a spot belong together; the cord and its slider hang clear of the body.
    mesh = obj.data
    spot = [tuple(round(c, 5) for c in v.co) for v in mesh.vertices]
    root = {}

    def find(key):
        while root.setdefault(key, key) != key:
            root[key] = root[root[key]]
            key = root[key]
        return key

    for polygon in mesh.polygons:
        first = find(spot[polygon.vertices[0]])
        for i in polygon.vertices[1:]:
            root[find(spot[i])] = first
    widest = {}
    for i, v in enumerate(mesh.vertices):
        key = find(spot[i])
        widest[key] = max(widest.get(key, -1.0), v.co.x)
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bm.verts.ensure_lookup_table()
    cord = [v for v in bm.verts if widest[find(spot[v.index])] > 0.029]
    bmesh.ops.delete(bm, geom=cord, context="VERTS")
    bm.to_mesh(mesh)
    bm.free()
    mesh.transform(Matrix.Rotation(math.radians(TORCH_ROLL), 4, "X") @ TO_AHEAD)
    return obj


def torch():
    reset()
    obj = load_torch()
    obj.data.transform(TO_AHEAD.inverted())
    obj.name = obj.data.name = "SM_Torch"
    # Only the slot names travel: the game dresses this with the scan's own materials,
    # so each scanned material is swapped for an empty one of the same name.
    for i, scanned in enumerate(list(obj.data.materials)):
        wanted = scanned.name
        scanned.name = wanted + "_scan"
        obj.data.materials[i] = bpy.data.materials.new(wanted)
    export("SM_Torch", [obj])


def torch_skin(x, angle, offset):
    """A spot `offset` off the barrel; angles run from the player's right to the top."""
    a = math.radians(angle - TORCH_ROLL)
    radius = TORCH_RADIUS + offset
    return cm(x, -radius * math.cos(a), radius * math.sin(a))


def away_from_barrel(a, b):
    middle = (a + b) * 0.5
    return Vector((0.0, middle.y, middle.z)).normalized()


def torch_grip():
    """The right fist: fingers under and round the barrel, the thumb along the top to the switch."""
    roll = Matrix.Rotation(math.radians(TORCH_ROLL), 3, "X")
    slant = math.radians(50)  # of the barrel across the palm
    distal = Vector((math.sin(slant), 0.0, -math.cos(slant)))
    radial = Vector((math.cos(slant), 0.0, math.sin(slant)))
    middle_knuckle = cm(0.1, -(TORCH_RADIUS + 1.55), 0.0)
    x, y, z = REST_JOINTS[1][0]
    wrist = middle_knuckle - (distal * x + radial * y + distal.cross(radial) * z) * CM * HAND_SIZE
    # The wrist is cocked towards the little finger, so the forearm runs back almost
    # alongside the barrel, a little out to the right: on screen it leaves by the
    # lower right corner.
    grip = Grip(roll @ wrist, roll @ distal, roll @ radial, Vector((-0.98, -0.18, 0.02)))

    drift = ((0.55, 0.25, 0.05), (0.65, 0.30, 0.05), (0.75, 0.35, 0.10), (0.85, 0.45, 0.15))
    cup = (0.0, 0.0, 0.2, 0.5)  # the ring and little fingers' side of the palm curls round
    for digit in range(4):
        knuckle = grip.rest_point(digit, 0)
        knuckle -= Vector((0.0, knuckle.y, knuckle.z)).normalized() * cup[digit] * CM
        along = knuckle.x / CM
        angle = math.degrees(math.atan2(knuckle.z, -knuckle.y)) + TORCH_ROLL
        joints = wrap(torch_skin, knuckle, along, angle, drift[digit],
                      [bone_length(digit, k) for k in range(3)], [r * 0.86 for r in THICK[digit][1:]])
        grip.add(joints, [away_from_barrel(joints[k], joints[k + 1]) for k in range(3)])
    thumb = reach_for(4, grip.rest_point(4, 0),
                      [torch_skin(-0.9, 66, 1.85), torch_skin(1.3, 83, 1.15), torch_skin(3.2, 91, 1.45)])
    grip.add(thumb, [(grip.radial * 0.7 + grip.dorsal * 0.7).normalized()]
             + [away_from_barrel(thumb[k], thumb[k + 1]) for k in (1, 2)])
    return grip


def hand():
    reset()
    held_object = load_torch()
    held = Held([held_object])
    bpy.data.objects.remove(held_object)
    grip = torch_grip()
    result = join("SM_Hand", posed_hand(grip, held) + Sleeve(grip).parts())
    result.data.transform(TO_AHEAD.inverted())
    smart_uv(result)
    export("SM_Hand", [result])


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
# The flare pistol (CC0, see sources/SOURCES.md) and the left hand on it: barrel
# along +x, the origin in the top of the grip. The thumb lies on -y, which Unreal
# turns to the player's side.

# Down the middle of the curved grip, (x, z) in cm.
GRIP_LINE = ((-4.9, 0.9), (-7.3, -1.3), (-9.0, -3.7), (-9.8, -6.1), (-9.7, -8.5))


def load_flare_gun():
    parts = imported(bpy.ops.import_scene.fbx, os.path.join(SOURCES, "flare_gun.fbx"))
    skin = material("FlareGun")
    # The model comes broken open for loading; swing the barrel shut about its hinge.
    hinge = Vector((0.0, 0.0657, -0.0019))
    shut = (Matrix.Translation(hinge) @ Matrix.Rotation(math.radians(37.0), 4, "X")
            @ Matrix.Translation(-hinge))
    place = Matrix.Translation((0.0, 0.0, 0.007)) @ Matrix.Rotation(math.radians(-90), 4, "Z")
    for obj in parts:
        if obj.name.startswith("Barrel"):
            obj.data.transform(shut)
        obj.data.transform(place)
        obj.data.materials.clear()
        obj.data.materials.append(skin)
        obj.data.uv_layers[0].name = "UVMap"
    return parts


def grip_station(s):
    """The point `s` cm down the grip and the direction that faces its front strap."""
    points = [Vector((x, 0.0, z)) for x, z in GRIP_LINE]
    for a, b in zip(points, points[1:]):
        length = (b - a).length
        if s <= length or b == points[-1]:
            t = (b - a) / length
            return a + t * s, Vector((-t.z, 0.0, t.x))
        s -= length


def grip_coordinates(point):
    """Where a point near the grip sits: how far down it and how far round it."""
    best = min((((grip_station(i * 0.05)[0] - point / CM).xz.length, i * 0.05) for i in range(240)))
    s = best[1]
    centre, front = grip_station(s)
    away = point / CM - centre
    return s, math.degrees(math.atan2(away.y, away.dot(front)))


def pistol_grip(held):
    """The left hand: three fingers round the grip, the forefinger on the trigger, the thumb along the near side."""
    distal = Vector((0.92, 0.0, -0.39))
    radial = Vector((0.39, 0.0, 0.92))
    # The forearm runs back and a little out to the left, leaving by the lower left corner.
    grip = Grip(cm(-14.3, 2.75, -0.1), distal, radial, Vector((-0.97, 0.18, -0.12)), left=True)

    def grip_skin(s, angle, offset):
        centre, front = grip_station(s)
        a = math.radians(angle)
        out = front * math.cos(a) + Vector((0.0, 1.0, 0.0)) * math.sin(a)
        return centre * CM + out * (held.cast(centre * CM, out) + offset * CM)

    index = reach_for(0, grip.rest_point(0, 0), [cm(-0.6, 2.6, -2.1), cm(1.5, 1.7, -2.4), cm(1.3, -0.2, -2.4)])
    grip.add(index, [Vector((0, 1, 0)), Vector((0.45, 0.9, 0)).normalized(), Vector((1, 0.1, 0)).normalized()])
    drift = ((0.20, 0.10, 0.05), (0.15, 0.10, 0.00), (0.05, 0.00, 0.00))
    for digit, shift in zip((1, 2, 3), drift):
        knuckle = grip.rest_point(digit, 0)
        s, angle = grip_coordinates(knuckle)
        joints = wrap(grip_skin, knuckle, s, angle, shift, [bone_length(digit, k) for k in range(3)],
                      [r * 0.86 for r in THICK[digit][1:]])
        backs = []
        for k in range(3):
            middle = (joints[k] + joints[k + 1]) * 0.5 / CM
            centre = grip_station(grip_coordinates(middle * CM)[0])[0]
            backs.append((middle - centre).normalized())
        grip.add(joints, backs)
    thumb = reach_for(4, grip.rest_point(4, 0), [cm(-7.2, -1.9, 1.5), cm(-4.9, -2.65, 2.0), cm(-3.0, -2.6, 2.3)])
    grip.add(thumb, [(grip.radial * 0.7 + grip.dorsal * 0.7).normalized(),
                     Vector((0, -1, 0.25)).normalized(), Vector((0, -1, 0.25)).normalized()])
    return grip


def flare_gun():
    reset()
    gun = load_flare_gun()
    held = Held(gun)
    grip = pistol_grip(held)
    arm = join("arm", posed_hand(grip, held) + Sleeve(grip).parts())
    # The pistol keeps its own UVs, so only the hand is unwrapped.
    smart_uv(arm)
    result = join("SM_FlareGun", [arm] + gun)
    export("SM_FlareGun", [result])


BUILDERS = {"torch": torch, "hand": hand, "steamer": steamer, "fusebox": fusebox, "flare_gun": flare_gun}
# Naming pieces after the output folder builds only those.
for piece in sys.argv[sys.argv.index("--") + 2:] or list(BUILDERS):
    BUILDERS[piece]()
print("PROPS DONE")
