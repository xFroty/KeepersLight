"""Models, rigs and animates the thing from the sea.

    blender --background --python Tools/blender/build_creature.py -- <output folder>

Writes SK_Drowned.glb with Idle, Walk and Attack animations. It faces +X.
"""
import math
import os
import random
import sys

import bmesh
import bpy
from mathutils import Matrix, Quaternion, Vector, noise

OUT = os.path.abspath(sys.argv[sys.argv.index("--") + 1])
os.makedirs(OUT, exist_ok=True)
FPS = 30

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


def build_body():
    verts, radii, edges, index = [], [], [], {}

    def add(name, position, radius):
        index[name] = len(verts)
        verts.append(Vector(position))
        radii.append(radius)

    for name, (position, radius) in JOINTS.items():
        add(name, position, radius)

    chain = [("pelvis", "spine"), ("spine", "chest"), ("chest", "neck"), ("neck", "head"), ("head", "crown")]
    for side in "lr":
        chain += [("chest", "shoulder_" + side), ("shoulder_" + side, "elbow_" + side),
                  ("elbow_" + side, "wrist_" + side), ("wrist_" + side, "palm_" + side),
                  ("pelvis", "hip_" + side), ("hip_" + side, "knee_" + side),
                  ("knee_" + side, "ankle_" + side), ("ankle_" + side, "toe_" + side)]
        # Long hooked fingers.
        for f, spread in enumerate((-0.07, 0.0, 0.07)):
            knuckle, tip = "knuckle%d_%s" % (f, side), "tip%d_%s" % (f, side)
            palm = pos("palm_" + side)
            add(knuckle, palm + Vector((0.07, spread * 0.8, -0.08)), 0.017)
            add(tip, palm + Vector((0.17, spread * 1.3, -0.19)), 0.007)
            chain += [("palm_" + side, knuckle), (knuckle, tip)]
    edges = [(index[a], index[b]) for a, b in chain]

    mesh = bpy.data.meshes.new("body")
    mesh.from_pydata(verts, edges, [])
    obj = bpy.data.objects.new("SK_Drowned", mesh)
    bpy.context.collection.objects.link(obj)
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)

    skin = obj.modifiers.new("skin", "SKIN")
    for i, vertex in enumerate(mesh.skin_vertices[0].data):
        vertex.radius = (radii[i], radii[i])
        vertex.use_root = i == index["pelvis"]
    sub = obj.modifiers.new("sub", "SUBSURF")
    sub.levels = 2
    bpy.ops.object.modifier_apply(modifier=skin.name)
    bpy.ops.object.modifier_apply(modifier=sub.name)

    remesh = obj.modifiers.new("remesh", "REMESH")
    remesh.mode = "VOXEL"
    remesh.voxel_size = 0.016
    bpy.ops.object.modifier_apply(modifier=remesh.name)

    # Waterlogged, lumpy skin with ribs showing.
    mesh = obj.data
    normals = [v.normal.copy() for v in mesh.vertices]
    for vertex, normal in zip(mesh.vertices, normals):
        p = vertex.co
        lumps = noise.noise(p * 11.0) * 0.012 + noise.noise(p * 34.0) * 0.005
        ribs = 0.0
        if 1.34 < p.z < 1.62 and abs(p.y) < 0.2:
            ribs = math.sin(p.z * 95.0) * 0.008
        vertex.co = p + normal * (lumps + ribs)

    decimate = obj.modifiers.new("decimate", "DECIMATE")
    decimate.ratio = 0.22
    bpy.ops.object.modifier_apply(modifier=decimate.name)
    for polygon in obj.data.polygons:
        polygon.use_smooth = True

    obj.data.materials.clear()
    obj.data.materials.append(bpy.data.materials.new("DrownedSkin"))
    obj.data.materials.append(bpy.data.materials.new("DrownedEyes"))
    return obj


def add_extras(body):
    """Eyes and trailing weed, each welded to one bone."""
    extras = []

    def attach(bm, bone, slot):
        mesh = bpy.data.meshes.new("extra")
        bm.to_mesh(mesh)
        bm.free()
        for name in ("DrownedSkin", "DrownedEyes"):
            mesh.materials.append(bpy.data.materials[name])
        for polygon in mesh.polygons:
            polygon.material_index = slot
        obj = bpy.data.objects.new("extra", mesh)
        bpy.context.collection.objects.link(obj)
        group = obj.vertex_groups.new(name=bone)
        group.add([v.index for v in mesh.vertices], 1.0, "REPLACE")
        extras.append(obj)

    for s in (-1.0, 1.0):
        eye = bmesh.new()
        bmesh.ops.create_icosphere(eye, subdivisions=2, radius=0.014)
        bmesh.ops.translate(eye, vec=Vector((0.452, 0.036 * s, 1.894)), verts=eye.verts)
        attach(eye, "head", 1)

    rng = random.Random(9)
    for bone, centre, count, spread in (("head", (0.34, 0, 1.93), 26, 0.09), ("chest", (0.06, 0, 1.72), 14, 0.2),
                                        ("forearm_l", (0.1, 0.38, 1.05), 5, 0.04),
                                        ("forearm_r", (0.1, -0.38, 1.05), 5, 0.04)):
        for _ in range(count):
            start = Vector(centre) + Vector((rng.uniform(-spread, spread) * 0.5, rng.uniform(-spread, spread), 0))
            length = rng.uniform(0.16, 0.42)
            side = Vector((rng.uniform(-1, 1), rng.uniform(-1, 1), 0)).normalized() * rng.uniform(0.004, 0.01)
            drift = Vector((rng.uniform(-0.09, 0.02), rng.uniform(-0.04, 0.04), -length))
            bm = bmesh.new()
            corners = [start - side, start + side, start + drift * 0.5 + side * 0.7,
                       start + drift, start + drift * 0.5 - side * 0.7]
            bm.faces.new([bm.verts.new(c) for c in corners])
            attach(bm, bone, 0)
    return extras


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


def weigh(body):
    """Weights by distance to each bone, measured in that limb's thickness."""
    groups = {name: body.vertex_groups.new(name=name) for name in BONES}
    segments = {name: (pos(a), pos(b), (JOINTS[a][1] + JOINTS[b][1]) / 2) for name, (a, b, _) in BONES.items()}
    for vertex in body.data.vertices:
        p = vertex.co
        scores = []
        for name, (a, b, radius) in segments.items():
            if name.endswith("_l") and p.y < -0.02 or name.endswith("_r") and p.y > 0.02:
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
    rig = build_armature()
    weigh(body)
    extras = add_extras(body)

    bpy.ops.object.select_all(action="DESELECT")
    for obj in extras + [body]:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = body
    bpy.ops.object.join()
    body.data.validate()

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
                              export_apply=False, export_skins=True)

    print("EXPORTED SK_Drowned tris=%d" % sum(len(p.vertices) - 2 for p in body.data.polygons))

    # A preview so the model can be checked without opening Blender.
    for track in rig.animation_data.nla_tracks:
        track.mute = True
    attack_pose = os.environ.get("PREVIEW_POSE", "walk")
    {"walk": lambda: walk(0.12), "attack": lambda: attack(0.45), "idle": lambda: idle(0.25)}[attack_pose]()
    preview(os.path.join(OUT, "creature_preview.png"))


def preview(path):
    scene = bpy.context.scene
    camera = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    scene.collection.objects.link(camera)
    camera.location = (3.4, -2.2, 1.5)
    camera.rotation_euler = (Vector((0, 0, 1.05)) - camera.location).to_track_quat("-Z", "Y").to_euler()
    camera.data.lens = 55
    scene.camera = camera
    for location, energy in (((3, -3, 4), 220), ((-2, 3, 3), 160)):
        light = bpy.data.objects.new("l", bpy.data.lights.new("l", "AREA"))
        light.location = location
        light.data.energy = energy
        light.data.size = 2
        light.rotation_euler = (Vector((0, 0, 1)) - Vector(location)).to_track_quat("-Z", "Y").to_euler()
        scene.collection.objects.link(light)
    world = bpy.data.worlds.new("w")
    scene.world = world
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (0.12, 0.13, 0.15, 1)
    for name, color, emit in (("DrownedSkin", (0.09, 0.13, 0.11, 1), 0), ("DrownedEyes", (0.8, 0.9, 0.7, 1), 6)):
        mat = bpy.data.materials[name]
        mat.use_nodes = True
        shader = mat.node_tree.nodes["Principled BSDF"]
        shader.inputs["Base Color"].default_value = color
        shader.inputs["Roughness"].default_value = 0.3
        shader.inputs["Emission Color"].default_value = color
        shader.inputs["Emission Strength"].default_value = emit
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 24
    scene.render.resolution_x = 700
    scene.render.resolution_y = 800
    scene.render.filepath = path
    bpy.ops.render.render(write_still=True)


main()
