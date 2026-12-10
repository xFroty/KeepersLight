"""Simulates and renders the game's fire and smoke as flipbook textures.

    blender --background --python Tools/blender/build_vfx.py -- <output folder> [explosion] [fire] [puffs]

Mantaflow does the fluid simulation, Cycles renders it twice: once for the glow of the flames
(dimmed by the smoke in front of it) and once for how light falls on the smoke. The two are
packed into one atlas, so the game can choose the colours itself:

    R  heat, square-rooted
    G  light on the smoke
    B  unused
    A  opacity
"""
import math
import os
import random
import shutil
import sys
import time

import bpy
import numpy as np
from mathutils import Vector

ARGS = sys.argv[sys.argv.index("--") + 1:]
OUT = os.path.abspath(ARGS[0])
WANTED = ARGS[1:] or ["explosion", "fire", "puffs"]
# KEEPER_VFX_DRAFT=1 makes a quick low-resolution pass for tuning.
DRAFT = bool(os.environ.get("KEEPER_VFX_DRAFT"))
os.makedirs(OUT, exist_ok=True)


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    preferences = bpy.context.preferences.addons["cycles"].preferences
    for kind in ("OPTIX", "CUDA"):
        try:
            preferences.compute_device_type = kind
        except TypeError:
            continue
        preferences.get_devices()
        for device in preferences.devices:
            device.use = device.type == kind
        scene.cycles.device = "GPU"
        break
    scene.cycles.samples = 24 if DRAFT else 48
    scene.cycles.use_denoising = True
    for name, value in (("volume_biased", True), ("volume_step_rate", 0.5), ("volume_max_steps", 600),
                        ("volume_bounces", 2)):
        if hasattr(scene.cycles, name):
            setattr(scene.cycles, name, value)
    scene.render.film_transparent = True
    scene.view_settings.view_transform = "Raw"
    scene.render.image_settings.file_format = "OPEN_EXR"
    scene.render.image_settings.color_mode = "RGBA"
    scene.render.image_settings.color_depth = "16"
    return scene


def camera(scene, centre, size, pixels):
    """Orthographic, looking along +Y, framing a square of the given size."""
    data = bpy.data.cameras.new("camera")
    data.type = "ORTHO"
    data.ortho_scale = size
    obj = bpy.data.objects.new("camera", data)
    obj.location = (centre[0], centre[1] - 20.0, centre[2])
    obj.rotation_euler = (math.pi / 2, 0, 0)
    scene.collection.objects.link(obj)
    scene.camera = obj
    scene.render.resolution_x = scene.render.resolution_y = pixels


def sun(scene, strength, direction):
    data = bpy.data.lights.new("sun", "SUN")
    data.energy = strength
    data.angle = 0.4
    obj = bpy.data.objects.new("sun", data)
    obj.rotation_euler = Vector(direction).normalized().to_track_quat("-Z", "Y").to_euler()
    scene.collection.objects.link(obj)
    return obj


def ambient(scene, level):
    world = bpy.data.worlds.new("world")
    world.use_nodes = True
    background = world.node_tree.nodes["Background"]
    background.inputs["Color"].default_value = (level, level, level, 1.0)
    background.inputs["Strength"].default_value = 1.0
    scene.world = world


def math_node(tree, operation, a, b=None):
    node = tree.nodes.new("ShaderNodeMath")
    node.operation = operation
    for index, value in enumerate((a, b)):
        if value is None:
            continue
        if isinstance(value, (int, float)):
            node.inputs[index].default_value = value
        else:
            tree.links.new(value, node.inputs[index])
    return node.outputs[0]


def attribute(tree, name):
    node = tree.nodes.new("ShaderNodeAttribute")
    node.attribute_name = name
    return node.outputs["Fac"]


def volume_material(name, build):
    material = bpy.data.materials.new(name)
    material.use_nodes = True
    tree = material.node_tree
    tree.nodes.clear()
    output = tree.nodes.new("ShaderNodeOutputMaterial")
    tree.links.new(build(tree), output.inputs["Volume"])
    return material


def glow_material(heat_strength, smoke_density, flame_grid="flame"):
    """The flames give light; the smoke only swallows it."""
    def build(tree):
        density = attribute(tree, "density")
        absorb = tree.nodes.new("ShaderNodeVolumeAbsorption")
        absorb.inputs["Color"].default_value = (0, 0, 0, 1)
        tree.links.new(math_node(tree, "MULTIPLY", density, smoke_density), absorb.inputs["Density"])
        emit = tree.nodes.new("ShaderNodeEmission")
        flame = attribute(tree, flame_grid)
        hot = math_node(tree, "POWER", flame, 2.2)
        tree.links.new(math_node(tree, "MULTIPLY", hot, heat_strength), emit.inputs["Strength"])
        add = tree.nodes.new("ShaderNodeAddShader")
        tree.links.new(absorb.outputs[0], add.inputs[0])
        tree.links.new(emit.outputs[0], add.inputs[1])
        return add.outputs[0]
    return volume_material("glow", build)


def smoke_material(smoke_density):
    """Plain pale smoke, to catch how the light models it."""
    def build(tree):
        scatter = tree.nodes.new("ShaderNodeVolumeScatter")
        scatter.inputs["Color"].default_value = (0.8, 0.8, 0.8, 1)
        scatter.inputs["Anisotropy"].default_value = 0.1
        density = attribute(tree, "density")
        tree.links.new(math_node(tree, "MULTIPLY", density, smoke_density), scatter.inputs["Density"])
        return scatter.outputs[0]
    return volume_material("smoke", build)


def render_frame(path):
    bpy.context.scene.render.filepath = path
    bpy.ops.render.render(write_still=True)
    image = bpy.data.images.load(path + ".exr" if not path.endswith(".exr") else path)
    width, height = image.size
    pixels = np.empty(width * height * 4, dtype=np.float32)
    image.pixels.foreach_get(pixels)
    bpy.data.images.remove(image)
    # Rows run bottom to top in Blender; flip so row 0 is the top.
    return pixels.reshape(height, width, 4)[::-1].copy()


def save_png(path, rgba):
    height, width = rgba.shape[:2]
    image = bpy.data.images.new("out", width, height, alpha=True, float_buffer=False)
    image.colorspace_settings.name = "Non-Color"
    image.alpha_mode = "CHANNEL_PACKED"
    image.pixels.foreach_set(np.clip(rgba[::-1], 0, 1).astype(np.float32).ravel())
    image.filepath_raw = path
    image.file_format = "PNG"
    image.save()
    bpy.data.images.remove(image)


def ramp(heat):
    """The same colours the game's fire shader uses, for the preview."""
    stops = np.array([0.0, 0.1, 0.3, 0.55, 0.8, 1.0])
    colours = np.array([(0, 0, 0), (0.09, 0.004, 0), (0.55, 0.05, 0.004), (1.5, 0.35, 0.03),
                        (3.0, 1.3, 0.25), (4.5, 3.2, 1.4)])
    return np.stack([np.interp(heat, stops, colours[:, c]) for c in range(3)], axis=-1)


def preview(path, atlas):
    heat = atlas[..., 0] ** 2
    smoke = atlas[..., 1][..., None] * np.array([0.30, 0.27, 0.25])
    alpha = atlas[..., 3][..., None]
    background = np.array([0.012, 0.016, 0.028])
    colour = ramp(heat) + smoke * 0.55 + background * (1 - alpha)
    colour = colour / (1 + colour * 0.35)
    out = np.ones(atlas.shape, dtype=np.float32)
    out[..., :3] = np.clip(colour, 0, 1) ** (1 / 2.2)
    save_png(path, out)


def edge_fade(size):
    """Keeps anything that reached the frame's border from showing a straight cut."""
    t = np.linspace(0, 1, size)
    side = np.clip(np.minimum(t, 1 - t) / 0.07, 0, 1)
    side = side * side * (3 - 2 * side)
    return np.outer(side, side)


def pack(heats, lights, alphas, columns):
    size = heats[0].shape[0]
    rows = (len(heats) + columns - 1) // columns
    atlas = np.zeros((rows * size, columns * size, 4), dtype=np.float32)
    fade = edge_fade(size)
    peak = np.percentile(np.stack(heats), 99.9) + 1e-6
    light_peak = np.percentile(np.stack(lights), 99.7) + 1e-6
    for index, (heat, light, alpha) in enumerate(zip(heats, lights, alphas)):
        y, x = (index // columns) * size, (index % columns) * size
        cell = atlas[y:y + size, x:x + size]
        cell[..., 0] = np.sqrt(np.clip(heat / peak * fade, 0, 1))
        cell[..., 1] = np.clip(light / light_peak, 0, 1) * fade
        cell[..., 3] = np.clip(alpha, 0, 1) * fade
    return atlas


def simulate(name, domain_size, resolution, frames, flows, settings, noise=0):
    """Bakes one gas simulation. The domain stands on z = 0. Returns the domain object."""
    cache = os.path.join(OUT, "cache_" + name)
    shutil.rmtree(cache, ignore_errors=True)
    width, depth, height = domain_size
    bpy.ops.mesh.primitive_cube_add(size=1, location=(0, 0, height / 2))
    domain = bpy.context.object
    domain.scale = (width, depth, height)
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    modifier = domain.modifiers.new("Fluid", "FLUID")
    modifier.fluid_type = "DOMAIN"
    d = modifier.domain_settings
    d.domain_type = "GAS"
    d.resolution_max = resolution
    d.cache_directory = cache
    d.cache_type = "ALL"
    d.cache_frame_start = 1
    d.cache_frame_end = frames
    d.use_adaptive_timesteps = True
    for side in ("front", "back", "right", "left", "top"):
        setattr(d, "use_collision_border_" + side, False)
    d.use_collision_border_bottom = True
    for key, value in settings.items():
        setattr(d, key, value)
    if noise:
        d.use_noise = True
        d.noise_scale = noise
        d.noise_strength = 1.4
        d.noise_pos_scale = 2.0

    for flow in flows:
        flow()

    scene = bpy.context.scene
    scene.frame_start, scene.frame_end = 1, frames
    bpy.context.view_layer.objects.active = domain
    started = time.time()
    bpy.ops.fluid.bake_all()
    print("BAKED %s in %.0f s" % (name, time.time() - started))
    return domain


def emitter(location, scale, fuel, heat, inflow_frames=None, velocity=0.0, jitter=0.0,
            initial=(0, 0, 0), noise_size=0.0):
    def make():
        bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=3, radius=1, location=location)
        obj = bpy.context.object
        obj.scale = scale
        bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
        modifier = obj.modifiers.new("Fluid", "FLUID")
        modifier.fluid_type = "FLOW"
        f = modifier.flow_settings
        f.flow_type = "BOTH"
        f.flow_behavior = "INFLOW"
        f.fuel_amount = fuel
        f.temperature = heat
        f.volume_density = 1.0
        f.surface_distance = 1.0
        f.subframes = 2
        f.use_initial_velocity = True
        f.velocity_normal = velocity
        f.velocity_random = jitter
        f.velocity_coord = initial
        if noise_size:
            texture = bpy.data.textures.new("lumps", "CLOUDS")
            texture.noise_scale = noise_size
            texture.intensity = 1.1
            texture.contrast = 2.2
            f.use_texture = True
            f.noise_texture = texture
            f.texture_map_type = "AUTO"
            for frame in range(1, 160, 4):
                f.texture_offset = frame * 0.11
                f.keyframe_insert("texture_offset", frame=frame)
        if inflow_frames is not None:
            first, last = inflow_frames
            for frame, on in ((1, first <= 1), (first, True), (last + 1, False)):
                f.use_inflow = on
                f.keyframe_insert("use_inflow", frame=max(1, frame))
        obj.hide_render = True
    return make


def shoot(domain, frames, name, heat_strength, glow_density, smoke_density, light_direction):
    scene = bpy.context.scene
    glow = glow_material(heat_strength, glow_density)
    smoke = smoke_material(smoke_density)
    lamp = sun(scene, 5.0, light_direction)
    ambient(scene, 0.0)
    heats, lights, alphas = [], [], []
    temp = os.path.join(OUT, "cache_" + name, "frame")
    for frame in frames:
        scene.frame_set(frame)
        domain.data.materials.clear()
        domain.data.materials.append(glow)
        lamp.hide_render = True
        scene.world.node_tree.nodes["Background"].inputs["Color"].default_value = (0, 0, 0, 1)
        first = render_frame(temp + "_a")
        domain.data.materials[0] = smoke
        lamp.hide_render = False
        scene.world.node_tree.nodes["Background"].inputs["Color"].default_value = (0.25, 0.25, 0.25, 1)
        second = render_frame(temp + "_b")
        heats.append(first[..., 0])
        lights.append(second[..., 0])
        alphas.append(np.maximum(first[..., 3], second[..., 3]))
    return heats, lights, alphas


def explosion():
    scene = reset()
    count = 64
    length = 58
    resolution = 72 if DRAFT else 160
    # A core and a ring of lumps thrown their own ways, so the ball never reads as a ball.
    flows = [emitter((0, 0, 1.25), (0.55, 0.55, 0.5), fuel=3.5, heat=3.0, inflow_frames=(1, 7),
                     velocity=11.0, jitter=7.0, initial=(0, 0, 1.4), noise_size=0.35),
             emitter((0, 0, 0.35), (1.15, 1.15, 0.2), fuel=1.8, heat=2.0, inflow_frames=(1, 4),
                     velocity=10.0, jitter=4.0, noise_size=0.3)]
    spread = random.Random(7)
    for i in range(7):
        turn = i / 7 * math.tau + spread.uniform(-0.3, 0.3)
        out, up = spread.uniform(0.45, 0.8), spread.uniform(0.7, 2.0)
        size = spread.uniform(0.18, 0.34)
        flows.append(emitter(
            (math.cos(turn) * out, math.sin(turn) * out, up), (size, size, size),
            fuel=spread.uniform(2.0, 4.0), heat=3.0, inflow_frames=(1, spread.randint(3, 9)),
            velocity=6.0, jitter=3.0, noise_size=0.25,
            initial=(math.cos(turn) * spread.uniform(2.0, 4.5), math.sin(turn) * spread.uniform(2.0, 4.5),
                     spread.uniform(0.5, 3.5))))
    domain = simulate(
        "explosion", (6.0, 6.0, 6.0), resolution, length, flows,
        dict(alpha=0.2, beta=1.1, vorticity=0.5, flame_vorticity=1.7, burning_rate=0.34,
             flame_smoke=1.9, flame_max_temp=3.2, flame_ignition=1.2, use_dissolve_smoke=True,
             dissolve_speed=36, use_dissolve_smoke_log=True, time_scale=1.0),
        noise=0 if DRAFT else 2)
    camera(scene, (0, 0, 2.75), 5.5, 128 if DRAFT else 256)
    # More frames while it is all fire, fewer once it is only smoke drifting.
    first = 4
    picked = [min(length, first + round((i / (count - 1)) ** 1.35 * (length - first))) for i in range(count)]
    heats, lights, alphas = shoot(domain, picked, "explosion", 9.0, 16.0, 7.0, (-0.5, 0.6, -0.65))
    atlas = pack(heats, lights, alphas, 8)
    save_png(os.path.join(OUT, "vfx_explosion.png"), atlas)
    preview(os.path.join(OUT, "preview_explosion.png"), atlas)


def fire():
    scene = reset()
    count, lead, blend = 64, 40, 20
    length = lead + count + 1
    # Several small mouths rather than one disc, so the base breaks into tongues.
    spread = random.Random(11)
    flows = []
    for i in range(9):
        turn, out = i * 2.4, 0.19 * math.sqrt(i)
        size = spread.uniform(0.1, 0.19)
        flows.append(emitter((math.cos(turn) * out, math.sin(turn) * out, 0.32 + spread.uniform(-0.04, 0.08)),
                             (size, size, size * 0.6), fuel=spread.uniform(0.8, 1.5), heat=2.0,
                             velocity=0.5, jitter=1.1, noise_size=0.16))
    domain = simulate(
        "fire", (2.6, 2.6, 4.4), 80 if DRAFT else 160, length, flows,
        dict(alpha=0.02, beta=2.2, vorticity=0.3, flame_vorticity=1.2, burning_rate=0.5,
             flame_smoke=0.2, flame_max_temp=2.6, flame_ignition=1.2, use_dissolve_smoke=True,
             dissolve_speed=12, time_scale=0.9),
        noise=0 if DRAFT else 2)
    camera(scene, (0, 0, 1.45), 2.5, 128 if DRAFT else 256)
    picked = list(range(lead - blend + 1, lead + count + 1))
    heats, lights, alphas = shoot(domain, picked, "fire", 7.0, 4.0, 3.0, (-0.5, 0.6, -0.65))
    # Soften the mouths themselves away; what shows is the flame rising off them.
    size = heats[0].shape[0]
    foot = np.clip((1.0 - np.linspace(0, 1, size)) / 0.2, 0, 1)[:, None] ** 1.5
    heats = [h * foot for h in heats]
    alphas = [a * foot for a in alphas]

    def loop(frames):
        # The last frames cross-fade into the ones that led up to the first, so it repeats unseen.
        body = [frame.copy() for frame in frames[blend:blend + count]]
        for i in range(blend):
            t = (i + 1) / (blend + 1)
            at = count - blend + i
            body[at] = body[at] * (1 - t) + frames[i] * t
        return body

    atlas = pack(loop(heats), loop(lights), loop(alphas), 8)
    save_png(os.path.join(OUT, "vfx_fire.png"), atlas)
    preview(os.path.join(OUT, "preview_fire.png"), atlas)


def puffs():
    """Four billows of smoke, rendered from noise: no simulation needed."""
    scene = reset()
    bpy.ops.mesh.primitive_cube_add(size=2.4)
    box = bpy.context.object

    def build(tree):
        coordinate = tree.nodes.new("ShaderNodeTexCoord")
        mapping = tree.nodes.new("ShaderNodeMapping")
        mapping.name = "mapping"
        tree.links.new(coordinate.outputs["Object"], mapping.inputs["Vector"])
        noise = tree.nodes.new("ShaderNodeTexNoise")
        noise.inputs["Scale"].default_value = 2.1
        noise.inputs["Detail"].default_value = 9.0
        noise.inputs["Roughness"].default_value = 0.68
        tree.links.new(mapping.outputs["Vector"], noise.inputs["Vector"])
        length = tree.nodes.new("ShaderNodeVectorMath")
        length.operation = "LENGTH"
        tree.links.new(coordinate.outputs["Object"], length.inputs[0])
        # Dense where the noise beats the distance from the middle.
        ball = math_node(tree, "SUBTRACT", 1.0, length.outputs["Value"])
        lumps = math_node(tree, "MULTIPLY", math_node(tree, "SUBTRACT", noise.outputs["Fac"], 0.5), 3.4)
        shape = math_node(tree, "ADD", ball, lumps)
        solid = math_node(tree, "MULTIPLY", math_node(tree, "SUBTRACT", shape, 0.28), 5.0)
        solid.node.use_clamp = True
        # Nothing at all past the unit ball, so the frame never cuts it.
        inside = math_node(tree, "MULTIPLY", ball, 6.0)
        inside.node.use_clamp = True
        scatter = tree.nodes.new("ShaderNodeVolumeScatter")
        scatter.inputs["Color"].default_value = (0.85, 0.85, 0.85, 1)
        tree.links.new(math_node(tree, "MULTIPLY", math_node(tree, "MULTIPLY", solid, inside), 6.5),
                       scatter.inputs["Density"])
        return scatter.outputs[0]

    material = volume_material("puff", build)
    box.data.materials.append(material)
    camera(scene, (0, 0, 0), 2.1, 256 if DRAFT else 512)
    sun(scene, 5.0, (-0.5, 0.6, -0.65))
    ambient(scene, 0.25)
    heats, lights, alphas = [], [], []
    temp = os.path.join(OUT, "cache_puffs")
    os.makedirs(temp, exist_ok=True)
    for index in range(4):
        material.node_tree.nodes["mapping"].inputs["Location"].default_value = (index * 7.3, index * 3.1, 0)
        frame = render_frame(os.path.join(temp, "puff%d" % index))
        heats.append(np.zeros_like(frame[..., 0]))
        lights.append(frame[..., 0])
        alphas.append(frame[..., 3])
    atlas = pack(heats, lights, alphas, 2)
    save_png(os.path.join(OUT, "vfx_puffs.png"), atlas)
    preview(os.path.join(OUT, "preview_puffs.png"), atlas)


for wanted in WANTED:
    started = time.time()
    {"explosion": explosion, "fire": fire, "puffs": puffs}[wanted]()
    shutil.rmtree(os.path.join(OUT, "cache_" + wanted), ignore_errors=True)
    print("VFX %s done in %.0f s" % (wanted, time.time() - started))
print("VFX DONE")
