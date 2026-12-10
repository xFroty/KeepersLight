"""Models, rigs and animates the thing from the sea: a drowned sailor.

    blender --background --python Tools/blender/build_creature.py -- <output folder>

Writes SK_Drowned.glb with Idle, Walk and Attack animations. It faces +X.

The body is described as a distance field (muscles, ribs, a skull, fingers), turned into a
mesh, and dressed in what is left of a sailor's clothes. Vertex colour tells the game's
material what each part is: red cloth, green weed and rope, blue bone and barnacles.
"""
import math
import os
import random
import sys

import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Quaternion, Vector, noise
from mathutils.bvhtree import BVHTree

OUT = os.path.abspath(sys.argv[sys.argv.index("--") + 1])
os.makedirs(OUT, exist_ok=True)
FPS = 30
SKIN, CLOTH, WEED, BONE = (0.0, 0.0, 0.0), (1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0)
BODY_TRIANGLES = 19000

# joint -> (position, thickness)
JOINTS = {
    "pelvis": ((0.00, 0.00, 1.06), 0.115),
    "spine": ((0.02, 0.00, 1.33), 0.085),
    "chest": ((0.12, 0.00, 1.62), 0.175),
    "neck": ((0.25, 0.00, 1.80), 0.060),
    "head": ((0.35, 0.00, 1.86), 0.105),
    "crown": ((0.47, 0.00, 1.88), 0.070),
}
for side, s in (("l", 1.0), ("r", -1.0)):
    JOINTS.update({
        "shoulder_" + side: ((0.11, 0.23 * s, 1.67), 0.080),
        "elbow_" + side: ((0.07, 0.36 * s, 1.17), 0.046),
        "wrist_" + side: ((0.21, 0.38 * s, 0.72), 0.034),
        "palm_" + side: ((0.27, 0.38 * s, 0.60), 0.040),
        "hip_" + side: ((0.00, 0.12 * s, 1.01), 0.095),
        "knee_" + side: ((0.11, 0.15 * s, 0.56), 0.057),
        "ankle_" + side: ((-0.02, 0.16 * s, 0.11), 0.040),
        "toe_" + side: ((0.23, 0.17 * s, 0.035), 0.032),
    })

# bone -> (head joint, tail joint, parent bone)
BONES = {
    "pelvis": ("pelvis", "spine", "root"),
    "spine": ("spine", "chest", "pelvis"),
    "chest": ("chest", "neck", "spine"),
    "neck": ("neck", "head", "chest"),
    "head": ("head", "crown", "neck"),
}
for side in "lr":
    BONES.update({
        "upperarm_" + side: ("shoulder_" + side, "elbow_" + side, "chest"),
        "forearm_" + side: ("elbow_" + side, "wrist_" + side, "upperarm_" + side),
        "hand_" + side: ("wrist_" + side, "palm_" + side, "forearm_" + side),
        "thigh_" + side: ("hip_" + side, "knee_" + side, "pelvis"),
        "shin_" + side: ("knee_" + side, "ankle_" + side, "thigh_" + side),
        "foot_" + side: ("ankle_" + side, "toe_" + side, "shin_" + side),
    })


def pos(joint):
    return Vector(JOINTS[joint][0])


# ------------------------------------------------------------------ distance field

class Field:
    """A signed distance field on a grid; negative is inside."""

    def __init__(self, low, high, step):
        self.step = step
        self.low = low
        self.shape = tuple(int(math.ceil((h - l) / step)) + 1 for l, h in zip(low, high))
        self.values = np.full(self.shape, 1.0, np.float32)
        self.axes = [low[i] + np.arange(self.shape[i], dtype=np.float32) * step for i in range(3)]

    def _apply(self, shape, blend, cut):
        low, high, distance = shape
        window = []
        for i in range(3):
            first = max(0, int((low[i] - blend - 0.03 - self.low[i]) / self.step))
            last = min(self.shape[i], int((high[i] + blend + 0.03 - self.low[i]) / self.step) + 2)
            window.append(slice(first, last))
        window = tuple(window)
        d = distance(self.axes[0][window[0]][:, None, None], self.axes[1][window[1]][None, :, None],
                     self.axes[2][window[2]][None, None, :]).astype(np.float32)
        a = self.values[window]
        if cut:
            h = np.clip(0.5 - 0.5 * (a + d) / blend, 0.0, 1.0)
            self.values[window] = a * (1 - h) - d * h + blend * h * (1 - h)
        else:
            h = np.clip(0.5 + 0.5 * (a - d) / blend, 0.0, 1.0)
            self.values[window] = a * (1 - h) + d * h - blend * h * (1 - h)

    def add(self, shape, blend=0.012):
        self._apply(shape, blend, False)

    def cut(self, shape, blend=0.008):
        self._apply(shape, blend, True)

    def chain(self, points, radii, blend=0.012):
        for i in range(len(points) - 1):
            self.add(limb(points[i], points[i + 1], radii[i], radii[i + 1]), blend)

    def surface(self):
        """Naive surface nets: a vertex in every cell the surface passes through."""
        v = self.values
        inside = v < 0
        cells = np.array(self.shape) - 1
        keys, points, edges = [], [], []
        for axis in range(3):
            lower = [slice(None)] * 3
            upper = [slice(None)] * 3
            lower[axis] = slice(None, -1)
            upper[axis] = slice(1, None)
            crossing = inside[tuple(lower)] != inside[tuple(upper)]
            nodes = np.argwhere(crossing)
            a, b = v[tuple(lower)][crossing], v[tuple(upper)][crossing]
            at = nodes.astype(np.float64)
            at[:, axis] += a / (a - b)
            second, third = (axis + 1) % 3, (axis + 2) % 3
            around = []
            for ds, dt in ((-1, -1), (0, -1), (0, 0), (-1, 0)):
                cell = nodes.copy()
                cell[:, second] += ds
                cell[:, third] += dt
                valid = np.all((cell >= 0) & (cell < cells), axis=1)
                key = np.where(valid, np.ravel_multi_index(np.clip(cell, 0, cells - 1).T, tuple(cells)), -1)
                around.append(key)
                keys.append(key[valid])
                points.append(at[valid])
            edges.append((np.stack(around, axis=1), a < 0))
        keys, points = np.concatenate(keys), np.concatenate(points)
        used, which = np.unique(keys, return_inverse=True)
        count = np.bincount(which)
        vertices = np.stack([np.bincount(which, points[:, i]) / count for i in range(3)], axis=1)
        vertices = vertices * self.step + np.array(self.low)
        faces = []
        for around, outward in edges:
            whole = np.all(around >= 0, axis=1)
            quads = np.searchsorted(used, around[whole])
            flip = ~outward[whole]
            quads[flip] = quads[flip][:, ::-1]
            faces.append(quads)
        return vertices.tolist(), np.concatenate(faces).tolist()


def ball(centre, radius):
    c = np.array(centre)
    return c - radius, c + radius, lambda x, y, z: np.sqrt((x - c[0]) ** 2 + (y - c[1]) ** 2 + (z - c[2]) ** 2) - radius


def egg(centre, radii, tilt=0.0):
    """An ellipsoid, leaning forward by `tilt` degrees."""
    c = np.array(centre)
    rx, ry, rz = radii
    cos, sin = math.cos(math.radians(tilt)), math.sin(math.radians(tilt))

    def distance(x, y, z):
        dx, dy, dz = x - c[0], y - c[1], z - c[2]
        u, w = dx * cos - dz * sin, dx * sin + dz * cos
        k0 = np.sqrt((u / rx) ** 2 + (dy / ry) ** 2 + (w / rz) ** 2)
        k1 = np.sqrt((u / rx ** 2) ** 2 + (dy / ry ** 2) ** 2 + (w / rz ** 2) ** 2)
        return k0 * (k0 - 1) / np.maximum(k1, 1e-6)

    reach = max(radii)
    return c - reach, c + reach, distance


def limb(start, end, start_radius, end_radius):
    """A capsule that tapers from one end to the other."""
    a, b = np.array(start, np.float64), np.array(end, np.float64)
    ab = b - a
    length = max(ab.dot(ab), 1e-9)

    def distance(x, y, z):
        px, py, pz = x - a[0], y - a[1], z - a[2]
        t = np.clip((px * ab[0] + py * ab[1] + pz * ab[2]) / length, 0.0, 1.0)
        return (np.sqrt((px - ab[0] * t) ** 2 + (py - ab[1] * t) ** 2 + (pz - ab[2] * t) ** 2)
                - (start_radius + (end_radius - start_radius) * t))

    reach = max(start_radius, end_radius)
    return np.minimum(a, b) - reach, np.maximum(a, b) + reach, distance


# ------------------------------------------------------------------ the body

def rib_paths():
    """Six pairs of ribs, from the spine round to just short of the breastbone."""
    paths = []
    for i in range(6):
        height = 1.655 - i * 0.052
        # The chest leans forward, and each ring is a little wider than the one above.
        middle = 0.115 - i * 0.017
        deep = 0.110 + math.sin((i + 1) / 7 * math.pi) * 0.022
        wide = 0.140 + math.sin((i + 1.4) / 8 * math.pi) * 0.030
        for s in (1.0, -1.0):
            path = []
            for k in range(9):
                angle = math.radians(18 + k * 19.5)
                path.append((middle + math.cos(angle) * deep, s * math.sin(angle) * wide,
                             height - math.cos(angle) * 0.038))
            paths.append(path)
    return paths


def finger_paths(s):
    """Where the four fingers and the thumb of one hand run."""
    y = 0.38 * s
    paths = []
    for f in range(4):
        off = (f - 1.5) * 0.027 * s
        reach = (0.9, 1.0, 1.04, 0.86)[f]
        paths.append(([(0.250, y + off * 0.7, 0.655), (0.283, y + off, 0.590),
                       (0.283 + 0.050 * reach, y + off * 1.35, 0.590 - 0.085 * reach),
                       (0.283 + 0.075 * reach, y + off * 1.5, 0.590 - 0.172 * reach)],
                      [0.017, 0.0135, 0.0105, 0.0065]))
    paths.append(([(0.235, y - 0.025 * s, 0.675), (0.285, y - 0.068 * s, 0.625),
                   (0.320, y - 0.083 * s, 0.560), (0.340, y - 0.078 * s, 0.505)],
                  [0.021, 0.015, 0.0110, 0.0065]))
    return paths


def sculpt():
    field = Field((-0.30, -0.58, -0.04), (0.60, 0.58, 2.05), 0.0062)

    # ---- trunk: a starved chest over a belly that has fallen in
    field.add(egg((0.095, 0, 1.545), (0.108, 0.150, 0.185), 20), 0.03)
    field.add(limb((0.105, -0.175, 1.668), (0.105, 0.175, 1.668), 0.062, 0.062), 0.05)
    field.chain([(0.015, 0, 1.12), (0.015, 0, 1.30), (0.055, 0, 1.45)], [0.078, 0.062, 0.080], 0.05)
    field.add(egg((0.000, 0, 1.055), (0.085, 0.140, 0.095)), 0.05)
    for s in (1.0, -1.0):
        field.add(limb((0.065, 0.105 * s, 1.130), (0.005, 0.140 * s, 1.065), 0.022, 0.030), 0.02)
        field.add(egg((-0.012, 0.088 * s, 1.610), (0.034, 0.058, 0.095), 22), 0.025)
        field.add(egg((0.165, 0.070 * s, 1.625), (0.040, 0.068, 0.048), 25), 0.03)
    # A bite out of the right side, down to the ribs.
    field.cut(egg((0.175, -0.140, 1.475), (0.062, 0.062, 0.100), 20), 0.014)
    field.cut(egg((0.175, 0.000, 1.320), (0.080, 0.110, 0.095)), 0.04)
    for path in rib_paths():
        field.chain(path, [0.0095] * len(path), 0.008)
    field.chain([(0.222, 0, 1.655), (0.220, 0, 1.560), (0.200, 0, 1.495)], [0.021, 0.019, 0.010], 0.012)
    for s in (1.0, -1.0):
        field.chain([(0.215, 0.012 * s, 1.672), (0.190, 0.095 * s, 1.690), (0.125, 0.200 * s, 1.715)],
                    [0.016, 0.013, 0.017], 0.012)
    for point in ((-0.070, 0, 1.12), (-0.058, 0, 1.19), (-0.050, 0, 1.26), (-0.048, 0, 1.33), (-0.042, 0, 1.40),
                  (-0.032, 0, 1.47), (-0.022, 0, 1.54), (-0.006, 0, 1.61), (0.022, 0, 1.68), (0.080, 0, 1.745),
                  (0.150, 0, 1.800)):
        field.add(ball(point, 0.017), 0.012)

    # ---- neck, with the cords standing out
    field.add(limb((0.20, 0, 1.745), (0.355, 0, 1.865), 0.050, 0.043), 0.035)
    for s in (1.0, -1.0):
        field.add(limb((0.355, 0.052 * s, 1.850), (0.225, 0.020 * s, 1.690), 0.015, 0.012), 0.012)
        field.add(limb((0.280, 0.040 * s, 1.800), (0.130, 0.130 * s, 1.715), 0.022, 0.030), 0.025)

    # ---- the skull, barely covered
    field.add(egg((0.376, 0, 1.910), (0.098, 0.079, 0.086)), 0.02)
    field.add(egg((0.432, 0, 1.870), (0.052, 0.056, 0.052)), 0.018)
    field.chain([(0.452, -0.056, 1.910), (0.478, -0.020, 1.921), (0.478, 0.020, 1.921), (0.452, 0.056, 1.910)],
                [0.015, 0.019, 0.019, 0.015], 0.008)
    for s in (1.0, -1.0):
        field.chain([(0.466, 0.050 * s, 1.868), (0.440, 0.068 * s, 1.868), (0.385, 0.072 * s, 1.868)],
                    [0.015, 0.014, 0.010], 0.01)
        field.cut(ball((0.474, 0.034 * s, 1.889), 0.029), 0.004)
        field.cut(egg((0.420, 0.074 * s, 1.835), (0.045, 0.026, 0.028), -20), 0.02)
    field.cut(egg((0.492, 0, 1.861), (0.026, 0.012, 0.019)), 0.004)
    field.chain([(0.430, -0.040, 1.842), (0.468, -0.027, 1.840), (0.481, 0, 1.840), (0.468, 0.027, 1.840),
                 (0.430, 0.040, 1.842)], [0.012, 0.014, 0.014, 0.014, 0.012], 0.01)
    field.cut(egg((0.470, 0, 1.806), (0.060, 0.040, 0.027), -12), 0.006)
    # The lower jaw hangs.
    field.chain([(0.376, -0.060, 1.855), (0.392, -0.052, 1.790), (0.446, -0.034, 1.766), (0.468, 0, 1.762),
                 (0.446, 0.034, 1.766), (0.392, 0.052, 1.790), (0.376, 0.060, 1.855)],
                [0.012, 0.015, 0.012, 0.014, 0.012, 0.015, 0.012], 0.008)

    for side, s in (("l", 1.0), ("r", -1.0)):
        shoulder, elbow = pos("shoulder_" + side), pos("elbow_" + side)
        wrist = pos("wrist_" + side)
        # ---- arm: knotted joints on thin shafts
        field.add(ball(shoulder + Vector((0, 0.008 * s, -0.012)), 0.064), 0.03)
        field.chain([shoulder, shoulder.lerp(elbow, 0.45), elbow], [0.047, 0.041, 0.029], 0.02)
        field.add(ball(elbow, 0.036), 0.014)
        for across, thick in ((0.017, 0.024), (-0.017, 0.021)):
            field.chain([elbow + Vector((0, across * s, 0)), wrist + Vector((0, across * 0.9 * s, 0))],
                        [thick, 0.016], 0.012)
        field.add(limb(elbow, elbow.lerp(wrist, 0.45), 0.034, 0.024), 0.02)
        field.add(ball(wrist, 0.026), 0.012)
        field.add(egg((0.238, 0.380 * s, 0.655), (0.026, 0.048, 0.058), -30), 0.014)

        # ---- leg
        hip, knee, ankle = pos("hip_" + side), pos("knee_" + side), pos("ankle_" + side)
        field.chain([hip, hip.lerp(knee, 0.4), knee], [0.080, 0.064, 0.040], 0.035)
        field.add(ball(knee, 0.047), 0.016)
        field.add(ball(knee + Vector((0.036, 0, 0.006)), 0.027), 0.01)
        field.chain([knee, ankle], [0.037, 0.025], 0.016)
        field.add(egg((0.040, 0.153 * s, 0.405), (0.043, 0.040, 0.115), 17), 0.025)
        field.add(ball(ankle, 0.034), 0.012)
        ball_of_foot = Vector((0.150, 0.170 * s, 0.040))
        field.add(limb(ankle, ball_of_foot, 0.037, 0.034), 0.02)
        field.add(ball((-0.052, 0.160 * s, 0.050), 0.036), 0.03)
        for t in range(4):
            off = (t - 1.5) * 0.026
            field.chain([ball_of_foot + Vector((0, off * 0.7, 0)), (0.205, 0.170 * s + off, 0.030),
                         (0.250 - abs(off) * 0.4, 0.170 * s + off * 1.25, 0.017)], [0.018, 0.013, 0.009], 0.006)
    return field


def paint(obj, colour):
    mesh = obj.data
    attribute = mesh.color_attributes.get("Col") or mesh.color_attributes.new("Col", "FLOAT_COLOR", "POINT")
    for vertex in mesh.vertices:
        value = colour(vertex.co) if callable(colour) else colour
        attribute.data[vertex.index].color = (value[0], value[1], value[2], 1.0)
    mesh.color_attributes.active_color = attribute


def make_object(name, vertices, faces, colour, slot=0, smooth=True):
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(vertices, [], faces)
    mesh.update()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    for material in ("DrownedSkin", "DrownedEyes"):
        mesh.materials.append(bpy.data.materials.get(material) or bpy.data.materials.new(material))
    for polygon in mesh.polygons:
        polygon.material_index = slot
        polygon.use_smooth = smooth
    paint(obj, colour)
    return obj


def apply(obj, modifier):
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.modifier_apply(modifier=modifier.name)


def build_body():
    vertices, faces = sculpt().surface()
    body = make_object("SK_Drowned", vertices, faces, SKIN)

    smooth = body.modifiers.new("smooth", "SMOOTH")
    smooth.factor = 0.5
    smooth.iterations = 2
    apply(body, smooth)

    # Waterlogged, pitted skin.
    mesh = body.data
    normals = [v.normal.copy() for v in mesh.vertices]
    for vertex, normal in zip(mesh.vertices, normals):
        p = vertex.co
        lumps = noise.noise(p * 14.0) * 0.0055 + noise.noise(p * 41.0) * 0.0028
        pits = -max(0.0, noise.noise(p * 27.0 + Vector((7, 3, 1))) - 0.32) * 0.014
        vertex.co = p + normal * (lumps + pits)

    decimate = body.modifiers.new("decimate", "DECIMATE")
    decimate.ratio = BODY_TRIANGLES / sum(len(p.vertices) - 2 for p in body.data.polygons)
    apply(body, decimate)
    for polygon in body.data.polygons:
        polygon.use_smooth = True

    bones = [(Vector(path[i]), Vector(path[i + 1])) for path in rib_paths() for i in range(len(path) - 1)]

    def flesh(p):
        # The sockets, the nose and the open mouth are black holes.
        for s in (-1.0, 1.0):
            if p.x < 0.481 and (p - Vector((0.474, 0.034 * s, 1.889))).length < 0.0335:
                return CLOTH
        if (p.x - 0.470) ** 2 / 0.058 ** 2 + p.y ** 2 / 0.044 ** 2 + (p.z - 1.806) ** 2 / 0.031 ** 2 < 1.0:
            return CLOTH
        if (p - Vector((0.489, 0, 1.861))).length < 0.021:
            return CLOTH
        # Bare ribs inside the wound, and the scalp gone from one side of the skull.
        if p.y < -0.07 and p.x > 0.11 and 1.37 < p.z < 1.58:
            for a, b in bones:
                ab = b - a
                t = max(0.0, min(1.0, (p - a).dot(ab) / ab.length_squared))
                if (p - (a + ab * t)).length < 0.0145:
                    return BONE
        if (p - Vector((0.455, -0.048, 1.935))).length < 0.036 + noise.noise(p * 40.0) * 0.016:
            return BONE
        return SKIN

    paint(body, flesh)
    return body


# ------------------------------------------------------------------ what it wears

def cloth(name, field, keep, folds, triangles):
    """A garment: the surface of its own smooth shape, with only the cloth that is left."""
    vertices, faces = field.surface()
    kept = [f for f in faces if keep(sum((Vector(vertices[i]) for i in f), Vector()) / len(f))]
    used = sorted({i for f in kept for i in f})
    remap = {old: new for new, old in enumerate(used)}
    obj = make_object(name, [vertices[i] for i in used], [[remap[i] for i in f] for f in kept], CLOTH)
    normals = [v.normal.copy() for v in obj.data.vertices]
    for vertex, normal in zip(obj.data.vertices, normals):
        p = vertex.co
        # Folds run mostly downward.
        vertex.co = p + normal * folds * (noise.noise(Vector((p.x * 24.0, p.y * 24.0, p.z * 6.0)))
                                          + 0.4 * noise.noise(p * 55.0))
    decimate = obj.modifiers.new("decimate", "DECIMATE")
    decimate.ratio = min(1.0, triangles / sum(len(p.vertices) - 2 for p in obj.data.polygons))
    apply(obj, decimate)
    for polygon in obj.data.polygons:
        polygon.use_smooth = True
    paint(obj, CLOTH)
    return obj


def coat_shape():
    field = Field((-0.20, -0.50, 0.90), (0.34, 0.50, 1.85), 0.011)
    field.add(egg((0.083, 0, 1.550), (0.150, 0.186, 0.215), 20), 0.03)
    field.add(limb((0.105, -0.185, 1.662), (0.105, 0.185, 1.662), 0.084, 0.084), 0.05)
    field.chain([(0.015, 0, 1.12), (0.015, 0, 1.30), (0.050, 0, 1.45)], [0.112, 0.104, 0.135], 0.05)
    for side in "lr":
        shoulder, elbow, wrist = pos("shoulder_" + side), pos("elbow_" + side), pos("wrist_" + side)
        field.add(ball(shoulder, 0.088), 0.04)
        field.chain([shoulder, shoulder.lerp(elbow, 0.45), elbow, wrist], [0.071, 0.061, 0.056, 0.040], 0.02)
    return field


def trouser_shape():
    field = Field((-0.20, -0.32, 0.16), (0.24, 0.32, 1.20), 0.011)
    field.add(egg((0.002, 0, 1.065), (0.112, 0.168, 0.120)), 0.04)
    for side in "lr":
        hip, knee, ankle = pos("hip_" + side), pos("knee_" + side), pos("ankle_" + side)
        field.chain([hip, hip.lerp(knee, 0.4), knee], [0.098, 0.082, 0.062], 0.03)
        field.add(ball(knee + Vector((0.012, 0, 0)), 0.064), 0.02)
        field.chain([knee, knee.lerp(ankle, 0.35), ankle], [0.054, 0.062, 0.044], 0.02)
    return field


def cap_shape():
    field = Field((0.24, -0.12, 1.88), (0.52, 0.12, 2.04), 0.007)
    field.add(egg((0.378, 0, 1.912), (0.108, 0.089, 0.097)), 0.01)
    return field


def tube(name, points, radius, colour, sides=5, twist=0.55):
    vertices, faces = [], []
    for i, point in enumerate(points):
        ahead = (points[min(i + 1, len(points) - 1)] - points[max(i - 1, 0)]).normalized()
        side = ahead.orthogonal().normalized() if abs(ahead.z) > 0.9 else ahead.cross(Vector((0, 0, 1))).normalized()
        up = ahead.cross(side)
        for k in range(sides):
            # The twist reads as the lay of a rope.
            angle = math.tau * k / sides + i * twist
            thick = radius[i] if isinstance(radius, (list, tuple)) else radius
            vertices.append(point + (side * math.cos(angle) + up * math.sin(angle)) * thick)
    for i in range(len(points) - 1):
        for k in range(sides):
            a, b = i * sides + k, i * sides + (k + 1) % sides
            faces.append((a, b, b + sides, a + sides))
    return make_object(name, vertices, faces, colour)


def cone(name, base, tip, radius, colour, sides=5):
    axis = (tip - base).normalized()
    side = axis.orthogonal().normalized()
    up = axis.cross(side)
    vertices = [base + (side * math.cos(math.tau * k / sides) + up * math.sin(math.tau * k / sides)) * radius
                for k in range(sides)]
    vertices.append(tip)
    return make_object(name, vertices, [(k, (k + 1) % sides, sides) for k in range(sides)], colour, smooth=False)


def surface_ring(tree, centre, normal, count, lift):
    """Points hugging the body round `centre`, in the plane across `normal`."""
    normal = normal.normalized()
    side = normal.orthogonal().normalized()
    up = normal.cross(side)
    points = []
    for k in range(count):
        angle = math.tau * k / count
        out = side * math.cos(angle) + up * math.sin(angle)
        # Look inward from outside, so the ring takes the outermost surface.
        hit = tree.ray_cast(centre + out * 0.22, -out, 0.22)[0]
        points.append((hit if hit else centre + out * 0.09) + out * lift)
    for _ in range(2):
        points = [points[i] * 0.5 + (points[i - 1] + points[(i + 1) % count]) * 0.25 for i in range(count)]
    return points


def ribbon(rng, start, outward, length, width, segments=7):
    """A blade of weed hanging from `start`."""
    side = Vector((-outward.y, outward.x, 0.0))
    if side.length < 0.1:
        side = Vector((rng.uniform(-1, 1), rng.uniform(-1, 1), 0))
    side.normalize()
    lean = Vector((outward.x, outward.y, 0.0)) * rng.uniform(0.02, 0.07)
    phase = rng.uniform(0, 100)
    turn = rng.uniform(0.5, 2.2)
    vertices, faces = [], []
    for i in range(segments + 1):
        t = i / segments
        curl = Vector((noise.noise(Vector((phase, t * 3.0, 0))), noise.noise(Vector((phase, 0, t * 3.0))), 0))
        centre = start + lean * math.sin(t * math.pi * 0.6) + curl * 0.05 * t + Vector((0, 0, -length * t))
        half = Matrix.Rotation(t * turn, 3, "Z") @ side * width * (1.0 - 0.8 * t) * rng.uniform(0.7, 1.25)
        vertices += [centre - half, centre + half]
    for i in range(segments):
        faces.append((i * 2, i * 2 + 1, i * 2 + 3, i * 2 + 2))
    return make_object("weed", vertices, faces, WEED)


def barnacle(rng, at, normal, radius):
    side = normal.orthogonal().normalized()
    up = normal.cross(side)
    sides = 6
    vertices = []
    for ring, height in ((1.0, -0.2), (0.55, 0.75)):
        for k in range(sides):
            angle = math.tau * k / sides
            out = (side * math.cos(angle) + up * math.sin(angle)) * radius * ring * rng.uniform(0.8, 1.2)
            vertices.append(at + out + normal * radius * height)
    vertices.append(at + normal * radius * 0.25)
    faces = [(k, (k + 1) % sides, sides + (k + 1) % sides, sides + k) for k in range(sides)]
    faces += [(sides + k, sides + (k + 1) % sides, sides * 2) for k in range(sides)]
    return make_object("barnacle", vertices, faces, BONE, smooth=False)


def bind(obj, bone):
    group = obj.vertex_groups.new(name=bone)
    group.add([v.index for v in obj.data.vertices], 1.0, "REPLACE")


def add_extras(body):
    """Clothes, teeth, claws, eyes, rope, weed and barnacles.

    Returns the pieces welded to a single bone, and those that bend with the body.
    """
    rng = random.Random(9)
    rigid, soft = [], []
    tree = BVHTree.FromObject(body, bpy.context.evaluated_depsgraph_get())

    def ragged(p, scale=17.0):
        return noise.noise(p * scale) + noise.noise(p * scale * 3.1) * 0.4

    # ---- what is left of the clothes
    def coat(p):
        if p.z > 1.752 or (p.x > 0.19 and p.z > 1.70):
            return False
        if abs(p.y) > 0.215:
            return p.z > (0.99 if p.y > 0 else 1.34) + ragged(p) * 0.09
        if p.z < 1.13 + ragged(p) * 0.09:
            return False
        # Torn open down the front, and ripped away over the bad side.
        if p.x > 0.07 and abs(p.y - 0.012) < 0.035 + (1.70 - p.z) * 0.14 + ragged(p) * 0.03:
            return False
        if (p - Vector((0.17, -0.16, 1.45))).length < 0.12 + ragged(p) * 0.05:
            return False
        return noise.noise(p * 9.0 + Vector((3, 1, 8))) < 0.46

    def trousers(p):
        if abs(p.y) > 0.265 or p.z > 1.125:
            return False
        if p.z < (0.27 if p.y > 0 else 0.60) + ragged(p) * 0.11:
            return False
        return noise.noise(p * 11.0 + Vector((9, 4, 2))) < 0.48

    def cap(p):
        return p.x > 0.24 and p.z > 1.937 + (p.x - 0.40) * 0.30 + ragged(p, 30.0) * 0.006

    soft.append(cloth("coat", coat_shape(), coat, 0.011, 5200))
    soft.append(cloth("trousers", trouser_shape(), trousers, 0.008, 3000))
    soft.append(cloth("cap", cap_shape(), cap, 0.002, 500))

    # The skirts of the coat, hanging in strips behind.
    waist = Vector((0.0, 0.0, 1.15))
    columns, rows = 22, 7
    vertices, faces = [], []
    for c in range(columns + 1):
        angle = math.radians(105 + 150 * c / columns)
        out = Vector((math.cos(angle), math.sin(angle), 0))
        hit = tree.ray_cast(waist + out * 0.22, -out, 0.22)[0]
        radius = ((hit - waist).length if hit else 0.12) + 0.028
        length = 0.30 + noise.noise(Vector((c * 0.45, 0.0, 0.0))) * 0.16 + (0.07 if c % 5 else -0.05)
        for r in range(rows + 1):
            t = r / rows
            crease = noise.noise(Vector((c * 0.8, t * 2.0, 3.0))) * 0.025 * t
            vertices.append(waist + out * (radius + 0.075 * t + crease) + Vector((0, 0, -length * t)))
    for c in range(columns):
        for r in range(rows):
            # Slits where the cloth has parted.
            if c % 7 == 3 and r > 2:
                continue
            a = c * (rows + 1) + r
            faces.append((a, a + rows + 1, a + rows + 2, a + 1))
    tails = make_object("tails", vertices, faces, CLOTH)
    bind(tails, "pelvis")
    rigid.append(tails)

    # ---- rope: a belt with its end hanging, and what hung him round the neck
    belt = surface_ring(tree, Vector((0.012, 0, 1.115)), Vector((0, 0, 1)), 30, 0.030)
    soft.append(tube("belt", belt + belt[:1], 0.0125, WEED))
    knot = belt[2]
    soft.append(tube("tail", [knot + Vector((0.012 + 0.02 * math.sin(i * 0.9), 0.006 * i, -0.055 * i))
                              for i in range(8)], 0.011, WEED))
    collar = surface_ring(tree, Vector((0.275, 0, 1.775)), Vector((0.75, 0, 0.66)), 20, 0.014)
    soft.append(tube("noose", collar + collar[:1], 0.011, WEED))
    hang = []
    for i in range(11):
        z = 1.72 - i * 0.055
        y = 0.045 + math.sin(i * 0.5) * 0.02
        hit = tree.ray_cast(Vector((0.55, y, z)), Vector((-1, 0, 0)), 0.6)[0]
        hang.append(Vector(((max(hit.x, 0.16) if hit else 0.20) + 0.030, y, z)))
    soft.append(tube("hang", hang, 0.0105, WEED))

    # ---- teeth, eyes and claws
    for centre, deep, wide, down in ((1.829, 0.047, 0.040, -1.0), (1.773, 0.040, 0.034, 1.0)):
        for k in range(11):
            if rng.random() < 0.18:
                continue
            angle = math.radians(-62 + k * 12.4)
            base = Vector((0.446 + deep * math.cos(angle), wide * math.sin(angle), centre))
            tooth = cone("tooth", base, base + Vector((0.002, 0, down * rng.uniform(0.010, 0.020))),
                         rng.uniform(0.0036, 0.0052), BONE, 4)
            bind(tooth, "head")
            rigid.append(tooth)

    for s in (-1.0, 1.0):
        sphere = bmesh.new()
        bmesh.ops.create_icosphere(sphere, subdivisions=2, radius=0.0078)
        bmesh.ops.translate(sphere, vec=Vector((0.456, 0.033 * s, 1.889)), verts=sphere.verts)
        sphere.verts.ensure_lookup_table()
        sphere.verts.index_update()
        eye = make_object("eye", [v.co.copy() for v in sphere.verts],
                          [tuple(v.index for v in f.verts) for f in sphere.faces], SKIN, slot=1)
        sphere.free()
        bind(eye, "head")
        rigid.append(eye)

    for side, s in (("l", 1.0), ("r", -1.0)):
        for points, radii in finger_paths(s):
            # Swollen knuckles between thin joints.
            path, thick = [Vector(points[0])], [radii[0]]
            for i in range(1, len(points)):
                a, b = Vector(points[i - 1]), Vector(points[i])
                path += [a.lerp(b, 0.5), a.lerp(b, 0.85), b]
                thick += [min(radii[i - 1], radii[i]) * 0.92, radii[i] * 1.12, radii[i] * 1.18]
            thick[-1] = radii[-1]
            finger = tube("finger", path, thick, SKIN, sides=6, twist=0.0)
            bind(finger, "hand_" + side)
            rigid.append(finger)
            tip = Vector(points[-1])
            along = (tip - Vector(points[-2])).normalized()
            claw = cone("claw", tip - along * 0.008, tip + (along + Vector((0.45, 0, 0.0))).normalized() * 0.046,
                        0.0072, BONE)
            bind(claw, "hand_" + side)
            rigid.append(claw)

    # ---- weed: (bone, where, spread, how many, longest)
    for bone, centre, spread, count, longest in (
            ("head", (0.36, 0.0, 1.90), (0.05, 0.08, 0.03), 30, 0.30),
            ("chest", (0.08, 0.17, 1.71), (0.08, 0.06, 0.03), 11, 0.46),
            ("chest", (0.08, -0.17, 1.71), (0.08, 0.06, 0.03), 7, 0.40),
            ("chest", (-0.02, 0.0, 1.62), (0.02, 0.14, 0.08), 8, 0.42),
            ("pelvis", (0.0, 0.0, 1.10), (0.12, 0.16, 0.02), 11, 0.34),
            ("forearm_l", (0.12, 0.37, 1.02), (0.05, 0.04, 0.10), 7, 0.30),
            ("forearm_r", (0.12, -0.37, 1.02), (0.05, 0.04, 0.10), 5, 0.26),
            ("shin_r", (0.06, -0.155, 0.46), (0.03, 0.03, 0.08), 4, 0.20)):
        made = 0
        while made < count:
            aim = Vector(centre) + Vector([rng.uniform(-r, r) for r in spread])
            point, normal, _, _ = tree.find_nearest(aim)
            # Nothing grows across the face.
            if point.x > 0.43 and point.z > 1.74:
                continue
            blade = ribbon(rng, point + normal * 0.022, normal, rng.uniform(0.35, 1.0) * longest,
                           rng.uniform(0.004, 0.012))
            bind(blade, bone)
            rigid.append(blade)
            made += 1

    for centre, count, spread in (((0.10, 0.23, 1.76), 22, 0.07), ((0.38, -0.085, 1.92), 8, 0.03),
                                  ((-0.07, -0.06, 1.55), 18, 0.08), ((0.13, -0.41, 0.97), 11, 0.05),
                                  ((0.15, 0.17, 0.55), 7, 0.035)):
        for _ in range(count):
            aim = Vector(centre) + Vector([rng.gauss(0, spread * 0.5) for _ in range(3)])
            point, normal, _, _ = tree.find_nearest(aim)
            # Over the coat, the shell sits on top of it.
            raised = 0.020 if point.z > 1.14 and abs(point.y) < 0.215 and point.x < 0.30 else 0.0
            soft.append(barnacle(rng, point + normal * raised, normal,
                                 rng.uniform(0.006, 0.017) * (0.55 if point.z > 1.78 else 1.0)))
    return rigid, soft


# ------------------------------------------------------------------ rig and animation

def build_armature():
    data = bpy.data.armatures.new("rig")
    rig = bpy.data.objects.new("Rig", data)
    bpy.context.collection.objects.link(rig)
    bpy.context.view_layer.objects.active = rig
    bpy.ops.object.mode_set(mode="EDIT")
    root = data.edit_bones.new("root")
    root.head, root.tail = (0, 0, 0), (0, 0, 0.25)
    created = {"root": root}
    for name, (a, b, parent) in BONES.items():
        bone = data.edit_bones.new(name)
        bone.head, bone.tail = pos(a), pos(b)
        bone.parent = created[parent]
        created[name] = bone
    bpy.ops.object.mode_set(mode="OBJECT")
    return rig


def weigh(piece):
    """Weights by distance to each bone, measured in that limb's thickness."""
    groups = {name: piece.vertex_groups.new(name=name) for name in BONES}
    segments = {name: (pos(a), pos(b), (JOINTS[a][1] + JOINTS[b][1]) / 2) for name, (a, b, _) in BONES.items()}
    for vertex in piece.data.vertices:
        p = vertex.co
        # The whole skull, jaw and all, goes with the head.
        if p.x > 0.345 and p.z > 1.735:
            groups["head"].add([vertex.index], 1.0, "REPLACE")
            continue
        # The hands hang beside the thighs; each must follow only its own limb.
        side = "_l" if p.y > 0 else "_r"
        if abs(p.y) > 0.27 and p.z < 0.69:
            groups["hand" + side].add([vertex.index], 1.0, "REPLACE")
            continue
        arm = abs(p.y) > 0.28 and p.z < 1.60
        scores = []
        for name, (a, b, radius) in segments.items():
            if name.endswith("_l") and p.y < -0.02 or name.endswith("_r") and p.y > 0.02:
                continue
            if arm and not name.startswith(("upperarm", "forearm", "hand")):
                continue
            if not arm and p.z < 1.0 and name.startswith(("upperarm", "forearm", "hand")):
                continue
            ab = b - a
            t = max(0.0, min(1.0, (p - a).dot(ab) / ab.length_squared))
            distance = (p - (a + ab * t)).length
            scores.append((max(distance / radius, 0.35), name))
        scores.sort()
        top = [(1.0 / d ** 5, name) for d, name in scores[:3]]
        total = sum(w for w, _ in top)
        for weight, name in top:
            if weight / total > 0.02:
                groups[name].add([vertex.index], weight / total, "REPLACE")


def pose(rig, bone, pitch=0.0, roll=0.0, yaw=0.0):
    """Rotates a bone about the creature's own axes (degrees). Positive pitch tips up toward +X."""
    pose_bone = rig.pose.bones[bone]
    local = rig.data.bones[bone].matrix_local.to_3x3().inverted()
    q = Quaternion(local @ Vector((0, 0, 1)), math.radians(yaw))
    q = q @ Quaternion(local @ Vector((1, 0, 0)), math.radians(roll))
    q = q @ Quaternion(local @ Vector((0, 1, 0)), math.radians(pitch))
    pose_bone.rotation_mode = "QUATERNION"
    pose_bone.rotation_quaternion = q


def lift(rig, bone, height):
    pose_bone = rig.pose.bones[bone]
    local = rig.data.bones[bone].matrix_local.to_3x3().inverted()
    pose_bone.location = local @ Vector((0, 0, height))


def animate(rig, name, frames, frame_pose):
    action = bpy.data.actions.new(name)
    rig.animation_data_create()
    rig.animation_data.action = action
    for frame in range(frames + 1):
        for pose_bone in rig.pose.bones:
            pose_bone.rotation_mode = "QUATERNION"
            pose_bone.rotation_quaternion = (1, 0, 0, 0)
            pose_bone.location = (0, 0, 0)
        frame_pose(frame / frames)
        for pose_bone in rig.pose.bones:
            pose_bone.keyframe_insert("rotation_quaternion", frame=frame + 1)
            pose_bone.keyframe_insert("location", frame=frame + 1)
    rig.animation_data.action = None
    track = rig.animation_data.nla_tracks.new()
    track.name = name
    track.strips.new(name, 1, action)
    track.mute = True


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.scene.render.fps = FPS
    body = build_body()
    rigid, soft = add_extras(body)
    rig = build_armature()
    for piece in [body] + soft:
        weigh(piece)

    bpy.ops.object.select_all(action="DESELECT")
    for obj in rigid + soft + [body]:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = body
    bpy.ops.object.join()
    body.data.validate()
    body.data.color_attributes.active_color = body.data.color_attributes["Col"]

    # Just enough UVs for the skin material's blotches and bumps.
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(66), island_margin=0.002)
    bpy.ops.object.mode_set(mode="OBJECT")

    body.parent = rig
    modifier = body.modifiers.new("rig", "ARMATURE")
    modifier.object = rig

    def idle(t):
        breath = math.sin(t * math.tau)
        pose(rig, "spine", pitch=3 + breath * 2)
        pose(rig, "chest", pitch=2 + breath * 2.5)
        pose(rig, "head", pitch=-4 + breath * 2, roll=math.sin(t * math.tau) * 11)
        for side, s in (("l", 1), ("r", -1)):
            pose(rig, "upperarm_" + side, pitch=-4 - breath * 2, roll=s * breath * 2)
            pose(rig, "forearm_" + side, pitch=-8)

    def walk(t):
        phase = t * math.tau
        lift(rig, "pelvis", -0.05 + abs(math.cos(phase)) * 0.055)
        pose(rig, "pelvis", roll=math.sin(phase) * 5, yaw=math.sin(phase) * 7)
        pose(rig, "spine", pitch=9 + math.sin(phase * 2) * 3)
        pose(rig, "chest", pitch=8, yaw=-math.sin(phase) * 11, roll=-math.sin(phase) * 5)
        pose(rig, "neck", pitch=-6)
        pose(rig, "head", pitch=-10, roll=math.sin(phase + 0.7) * 9)
        for side, offset in (("l", 0.0), ("r", math.pi)):
            swing = math.sin(phase + offset)
            bend = max(0.0, math.cos(phase + offset))
            pose(rig, "thigh_" + side, pitch=-swing * 30 - bend * 14)
            pose(rig, "shin_" + side, pitch=8 + bend * 52)
            pose(rig, "foot_" + side, pitch=-bend * 14 + swing * 8)
            # The arms trail the legs and hang heavy.
            drag = math.sin(phase + offset + math.pi - 0.5)
            pose(rig, "upperarm_" + side, pitch=-8 - drag * 22)
            pose(rig, "forearm_" + side, pitch=-14 - max(0.0, drag) * 20)
            pose(rig, "hand_" + side, pitch=-drag * 12)

    def attack(t):
        raise_up = math.sin(min(t / 0.45, 1.0) * math.pi / 2)
        strike = max(0.0, min((t - 0.45) / 0.18, 1.0))
        recover = max(0.0, (t - 0.7) / 0.3)
        arm = (-135 * raise_up + 105 * strike) * (1 - recover)
        lean = (-10 * raise_up + 38 * strike) * (1 - recover)
        pose(rig, "spine", pitch=lean * 0.6)
        pose(rig, "chest", pitch=lean * 0.6)
        pose(rig, "head", pitch=-lean * 0.6 - 8 * raise_up * (1 - recover))
        for side, s in (("l", 1), ("r", -1)):
            pose(rig, "upperarm_" + side, pitch=arm, roll=s * 18 * raise_up * (1 - strike))
            pose(rig, "forearm_" + side, pitch=(-55 * raise_up + 40 * strike) * (1 - recover))
            pose(rig, "thigh_" + side, pitch=-14 * strike * (1 - recover) * (1 if side == "l" else -0.5))

    animate(rig, "Idle", 60, idle)
    animate(rig, "Walk", 32, walk)
    animate(rig, "Attack", 30, attack)
    for track in rig.animation_data.nla_tracks:
        track.mute = False

    bpy.ops.object.select_all(action="DESELECT")
    rig.select_set(True)
    body.select_set(True)
    bpy.context.view_layer.objects.active = rig
    bpy.ops.export_scene.gltf(filepath=os.path.join(OUT, "SK_Drowned.glb"), export_format="GLB",
                              use_selection=True, export_animation_mode="NLA_TRACKS",
                              export_apply=False, export_skins=True, export_vertex_color="ACTIVE",
                              export_active_vertex_color_when_no_material=True)

    print("EXPORTED SK_Drowned tris=%d" % sum(len(p.vertices) - 2 for p in body.data.polygons))

    # Previews so the model can be checked without opening Blender.
    for track in rig.animation_data.nla_tracks:
        track.mute = True
    attack_pose = os.environ.get("PREVIEW_POSE", "walk")
    {"walk": lambda: walk(0.12), "attack": lambda: attack(0.45), "idle": lambda: idle(0.25)}[attack_pose]()
    preview(body)


def preview(body):
    # The masks have been exported; now they can be turned into colours to look at.
    for item in body.data.color_attributes["Col"].data:
        r, g, b = item.color[0], item.color[1], item.color[2]
        colour = (0.17, 0.21, 0.18)
        for amount, other in ((r, (0.03, 0.04, 0.06)), (g, (0.03, 0.09, 0.02)), (b, (0.42, 0.38, 0.28))):
            colour = tuple(c + (o - c) * amount for c, o in zip(colour, other))
        item.color = (*colour, 1.0)

    scene = bpy.context.scene
    camera = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    scene.collection.objects.link(camera)
    scene.camera = camera
    for location, energy in (((3, -2.5, 3.5), 160), ((-2, 2.5, 3), 220), ((2.5, 2.5, 1.0), 40)):
        light = bpy.data.objects.new("l", bpy.data.lights.new("l", "AREA"))
        light.location = location
        light.data.energy = energy
        light.data.size = 1.2
        light.rotation_euler = (Vector((0, 0, 1.2)) - Vector(location)).to_track_quat("-Z", "Y").to_euler()
        scene.collection.objects.link(light)
    world = bpy.data.worlds.new("w")
    scene.world = world
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (0.10, 0.11, 0.13, 1)
    for name, emit in (("DrownedSkin", 0), ("DrownedEyes", 5)):
        mat = bpy.data.materials[name]
        mat.use_nodes = True
        shader = mat.node_tree.nodes["Principled BSDF"]
        shader.inputs["Roughness"].default_value = 0.42
        if emit:
            shader.inputs["Base Color"].default_value = (0.8, 0.9, 0.7, 1)
            shader.inputs["Emission Color"].default_value = (0.6, 1.0, 0.75, 1)
            shader.inputs["Emission Strength"].default_value = emit
        else:
            colours = mat.node_tree.nodes.new("ShaderNodeAttribute")
            colours.attribute_name = "Col"
            mat.node_tree.links.new(colours.outputs["Color"], shader.inputs["Base Color"])
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 32
    for name, where, target, lens, size in (
            ("creature_preview", (3.5, -1.9, 1.45), (0.05, 0, 1.05), 55, (700, 900)),
            ("creature_face", (1.35, -0.45, 1.86), (0.40, 0, 1.83), 85, (700, 700)),
            ("creature_back", (-2.8, 2.0, 1.7), (0.05, 0, 1.05), 55, (700, 900))):
        camera.location = where
        camera.rotation_euler = (Vector(target) - Vector(where)).to_track_quat("-Z", "Y").to_euler()
        camera.data.lens = lens
        scene.render.resolution_x, scene.render.resolution_y = size
        scene.render.filepath = os.path.join(OUT, name + ".png")
        bpy.ops.render.render(write_still=True)


main()
