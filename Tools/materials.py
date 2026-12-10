"""Builds the game's materials as node graphs. Used by import_art.py."""
import math

import unreal

tools = unreal.AssetToolsHelpers.get_asset_tools()
library = unreal.EditorAssetLibrary
editing = unreal.MaterialEditingLibrary

P = unreal.MaterialProperty
SAMPLER = {
    "Diffuse": unreal.MaterialSamplerType.SAMPLERTYPE_COLOR,
    "nor_dx": unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL,
    "Rough": unreal.MaterialSamplerType.SAMPLERTYPE_MASKS,
}
FLOAT = {
    1: unreal.CustomMaterialOutputType.CMOT_FLOAT1,
    2: unreal.CustomMaterialOutputType.CMOT_FLOAT2,
    3: unreal.CustomMaterialOutputType.CMOT_FLOAT3,
    4: unreal.CustomMaterialOutputType.CMOT_FLOAT4,
}

# Value noise, usable inside any custom node.
NOISE = """
struct FNoise {
    float h(float2 p) { return frac(sin(dot(p, float2(127.1, 311.7))) * 43758.5453); }
    float n(float2 p) {
        float2 i = floor(p), f = frac(p);
        f = f * f * (3 - 2 * f);
        return lerp(lerp(h(i), h(i + float2(1, 0)), f.x), lerp(h(i + float2(0, 1)), h(i + float2(1, 1)), f.x), f.y);
    }
} N;
"""


class Graph:
    """One material being built. Nodes are laid out roughly left to right."""

    def __init__(self, folder, name, **settings):
        path = folder + "/" + name
        if library.does_asset_exist(path):
            raise RuntimeError(path + " exists; run Tools/rebuild_art.ps1 to rebuild the materials")
        self.material = tools.create_asset(name, folder, unreal.Material, unreal.MaterialFactoryNew())
        for key, value in settings.items():
            self.material.set_editor_property(key, value)
        self.count = 0

    def node(self, kind, **properties):
        self.count += 1
        expression = editing.create_material_expression(
            self.material, kind, -1800 + 260 * (self.count % 6), 130 * self.count - 600)
        for key, value in properties.items():
            expression.set_editor_property(key, value)
        return expression

    def link(self, source, target, pin="", output=""):
        if not editing.connect_material_expressions(source, output, target, pin):
            raise RuntimeError("Could not connect to pin '%s' of %s; pins: %s" % (
                pin, target.get_class().get_name(),
                list(editing.get_material_expression_input_names(target))))

    def to(self, source, material_property, output=""):
        if not editing.connect_material_property(source, output, material_property):
            raise RuntimeError("Could not connect to %s" % material_property)

    def constant(self, *value):
        if len(value) == 1:
            return self.node(unreal.MaterialExpressionConstant, r=value[0])
        return self.node(unreal.MaterialExpressionConstant3Vector, constant=unreal.LinearColor(*value, 1.0))

    def scalar(self, name, default):
        return self.node(unreal.MaterialExpressionScalarParameter, parameter_name=name, default_value=default)

    def vector(self, name, color):
        return self.node(unreal.MaterialExpressionVectorParameter, parameter_name=name,
                         default_value=unreal.LinearColor(*color, 1.0))

    def weather(self, collection, name):
        return self.node(unreal.MaterialExpressionCollectionParameter, collection=collection, parameter_name=name)

    def custom(self, code, size, **inputs):
        pins = []
        for name in inputs:
            pin = unreal.CustomInput()
            pin.set_editor_property("input_name", name)
            pins.append(pin)
        expression = self.node(unreal.MaterialExpressionCustom, code=code, output_type=FLOAT[size], inputs=pins)
        for name, source in inputs.items():
            if isinstance(source, tuple):
                self.link(source[0], expression, name, source[1])
            else:
                self.link(source, expression, name)
        return expression

    def sample(self, texture, kind, uv=None, parameter=None):
        node_class = unreal.MaterialExpressionTextureSampleParameter2D if parameter \
            else unreal.MaterialExpressionTextureSample
        properties = {"texture": texture, "sampler_type": SAMPLER[kind]}
        if parameter:
            properties["parameter_name"] = parameter
        expression = self.node(node_class, **properties)
        if uv is not None:
            self.link(uv, expression, "UVs")
        return expression

    def world_position(self):
        return self.node(unreal.MaterialExpressionWorldPosition,
                         world_position_shader_offset=unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)

    def finish(self):
        editing.recompile_material(self.material)
        library.save_loaded_asset(self.material)
        return self.material


def weather_collection(folder):
    path = folder + "/MPC_Weather"
    if library.does_asset_exist(path):
        return library.load_asset(path)
    collection = tools.create_asset("MPC_Weather", folder, unreal.MaterialParameterCollection,
                                    unreal.MaterialParameterCollectionFactoryNew())
    parameters = []
    for name in ("Wetness", "Storm", "Rain"):
        parameter = unreal.CollectionScalarParameter()
        parameter.set_editor_property("parameter_name", name)
        parameter.set_editor_property("default_value", 0.0)
        parameters.append(parameter)
    collection.set_editor_property("scalar_parameters", parameters)
    library.save_loaded_asset(collection)
    return collection


def surface(folder, textures, weather):
    """Textured opaque surface that darkens and shines when wet."""
    g = Graph(folder, "M_PBR", used_with_nanite=True)
    coordinates = g.node(unreal.MaterialExpressionTextureCoordinate)
    uv = g.custom("return UV * Tiling;", 2, UV=coordinates, Tiling=g.scalar("Tiling", 1.0))
    base = textures("white_plaster_rough_02", "Diffuse")
    color = g.sample(base, "Diffuse", uv, "BaseColor")
    normal = g.sample(textures("white_plaster_rough_02", "nor_dx"), "nor_dx", uv, "Normal")
    rough = g.sample(textures("white_plaster_rough_02", "Rough"), "Rough", uv, "Rough")
    wet = g.weather(weather, "Wetness")
    g.to(g.custom("return lerp(C, dot(C, float3(0.3, 0.6, 0.1)), Bleach) * Tint * lerp(1.0, 0.55, Wet);", 3,
                  C=(color, "RGB"), Bleach=g.scalar("Bleach", 0.0), Tint=g.vector("Tint", (1, 1, 1)), Wet=wet),
         P.MP_BASE_COLOR)
    g.to(g.custom("return saturate(R * Scale) * lerp(1.0, 0.35, Wet);", 1,
                  R=(rough, "R"), Scale=g.scalar("RoughScale", 1.0), Wet=wet), P.MP_ROUGHNESS)
    g.to(g.scalar("Metallic", 0.0), P.MP_METALLIC)
    g.to(normal, P.MP_NORMAL, "RGB")
    return g.finish()


def instance(folder, name, parent, textures, source, tint=(1, 1, 1), **scalars):
    path = folder + "/" + name
    if library.does_asset_exist(path):
        result = library.load_asset(path)
    else:
        result = tools.create_asset(name, folder, unreal.MaterialInstanceConstant,
                                    unreal.MaterialInstanceConstantFactoryNew())
    editing.set_material_instance_parent(result, parent)
    for parameter, kind in (("BaseColor", "Diffuse"), ("Normal", "nor_dx"), ("Rough", "Rough")):
        editing.set_material_instance_texture_parameter_value(result, parameter, textures(source, kind))
    editing.set_material_instance_vector_parameter_value(result, "Tint", unreal.LinearColor(*tint, 1.0))
    for key, value in scalars.items():
        editing.set_material_instance_scalar_parameter_value(result, key, value)
    editing.update_material_instance(result)
    library.save_loaded_asset(result)
    return result


def coast_hlsl(shape):
    waves = " + ".join("%.1f * sin(%d * A + %.2f)" % (amp, lobes, phase) for amp, lobes, phase in shape.COAST)
    return "float A = atan2(P.y, P.x);\nfloat Coast = %.1f + %s;\nfloat R = length(P.xy);\n" % (
        shape.COAST_RADIUS, waves)


def terrain(folder, textures, weather, shape):
    """Turf and stone inland, mossy patches and slopes, sand toward the water. Mapped from above."""
    g = Graph(folder, "M_Terrain", tangent_space_normal=False)
    position = g.world_position()
    vertex_normal = g.node(unreal.MaterialExpressionVertexNormalWS)

    layers = {}
    for key, asset, metres in (("ground", "rocky_terrain_02", 3.2), ("moss", "mossy_rock", 2.6),
                               ("shore", "coast_sand_rocks_02", 3.0)):
        uv = g.custom("return P.xy / %.1f;" % (metres * 100), 2, P=position)
        layers[key] = {kind: g.sample(textures(asset, kind), kind, uv) for kind in ("Diffuse", "nor_dx", "Rough")}

    weights = g.custom(NOISE + coast_hlsl(shape) + """
float Wiggle = N.n(P.xy / 260) * 220 + N.n(P.xy / 80) * 90;
float Shore = saturate((R - (Coast - 720) + Wiggle - 150) / 180);
float Moss = saturate((N.n(P.xy / 650) * 0.65 + N.n(P.xy / 160) * 0.35 - 0.47) * 5);
float Steep = saturate((0.9 - Normal.z) * 7);
return float2(Shore, max(Moss, Steep) * (1 - Shore));
""", 2, P=position, Normal=vertex_normal)

    wet = g.weather(weather, "Wetness")
    blend = "lerp(lerp(G, M, W.y), S, W.x)"
    wide = g.sample(textures("rocky_terrain_02", "Diffuse"), "Diffuse",
                    g.custom("return float2(P.y, -P.x) / 2300.0;", 2, P=position))

    def mix(kind, output):
        return {"G": (layers["ground"][kind], output), "M": (layers["moss"][kind], output),
                "S": (layers["shore"][kind], output), "W": weights}

    g.to(g.custom(NOISE + """
float Macro = lerp(0.65, 1.25, N.n(P.xy / 900) * 0.6 + N.n(P.xy / 2900) * 0.4);
Macro *= lerp(1.0, clamp(Wide.g / 0.076, 0.45, 1.7), 0.5);
float Damp = saturate((%.1f + 30 - P.z) / 20);
// The mossy stone is paler than the turf around it.
float3 Stone = M * float3(0.62, 0.66, 0.55);
return lerp(lerp(G, Stone, W.y), S, W.x) * Macro * lerp(1.0, 0.6, saturate(Wet + Damp));
""" % shape.SEA_LEVEL, 3, P=position, Wet=wet, Wide=(wide, "RGB"), **mix("Diffuse", "RGB")), P.MP_BASE_COLOR)

    g.to(g.custom("""
float Damp = saturate((%.1f + 30 - P.z) / 20);
float Rough = %s;
return lerp(Rough, Rough * 0.3, saturate(Wet * 0.9 + Damp));
""" % (shape.SEA_LEVEL, blend), 1, P=position, Wet=wet, **mix("Rough", "R")), P.MP_ROUGHNESS)

    g.to(g.custom("""
float3 Map = %s;
return normalize(float3(Normal.xy + Map.xy * 0.9, Normal.z));
""" % blend, 3, Normal=vertex_normal, **mix("nor_dx", "RGB")), P.MP_NORMAL)
    g.to(g.constant(0.35), P.MP_SPECULAR)
    return g.finish()


# direction x, direction y, wavelength cm, height cm, steepness
SWELL = ((1.0, 0.3, 2600, 22, 0.55), (0.6, -0.8, 1730, 15, 0.6), (-0.3, 1.0, 1070, 9, 0.6),
         (0.9, 0.7, 610, 4.5, 0.55), (-0.9, -0.4, 5200, 34, 0.4), (0.1, -1.0, 430, 2.8, 0.5),
         (-0.8, 0.7, 3400, 18, 0.4))

# Bends the wave fronts so they never line up into stripes.
WARP = """
float2 Q2 = P.xy + (float2(N.n(P.xy / 1900 + 11), N.n(P.xy / 1600 - 7)) - 0.5) * 900
                 + (float2(N.n(P.xy / 520), N.n(P.xy / 470 + 3)) - 0.5) * 190;
"""


def waves_hlsl(waves):
    rows = []
    for wave in waves:
        dx, dy = wave[0], wave[1]
        length = math.hypot(dx, dy)
        k = math.tau / wave[2]
        rows.append("float4(%.4f, %.4f, %.6f, %.2f)" % (dx / length, dy / length, k, wave[3]))
    return "static const float4 W[%d] = {%s};\n" % (len(rows), ", ".join(rows))


def calm_hlsl(shape):
    # Still under the island, gentle at the water's edge, full out at sea.
    return coast_hlsl(shape) + """
float Water = Coast - 320;
float Calm = saturate((R - (Water - 300)) / 1900);
Calm *= 1 - saturate((R - 14000) / 40000) * 0.8;
Calm *= 1 + Storm * 0.8;
"""


def sea(folder, textures, weather, shape):
    g = Graph(folder, "M_Sea", tangent_space_normal=False)
    position = g.world_position()
    time = g.node(unreal.MaterialExpressionTime)
    storm = g.weather(weather, "Storm")

    steepness = "static const float Q[%d] = {%s};\n" % (len(SWELL), ", ".join("%.2f" % w[4] for w in SWELL))
    g.to(g.custom(NOISE + calm_hlsl(shape) + WARP + waves_hlsl(SWELL) + steepness + """
float3 Offset = 0;
for (int i = 0; i < %d; i++) {
    float T = W[i].z * dot(W[i].xy, Q2) - sqrt(981 * W[i].z) * Time;
    float Height = W[i].w * Calm;
    Offset.xy += W[i].xy * (Q[i] * Height * cos(T));
    Offset.z += Height * sin(T);
}
return Offset;
""" % len(SWELL), 3, P=position, Time=time, Storm=storm), P.MP_WORLD_POSITION_OFFSET)

    g.to(g.custom(NOISE + calm_hlsl(shape) + WARP + waves_hlsl(SWELL) + """
float3 Normal = float3(0, 0, 1);
for (int i = 0; i < %d; i++) {
    float T = W[i].z * dot(W[i].xy, Q2) - sqrt(981 * W[i].z) * Time;
    Normal.xy -= W[i].xy * (W[i].z * W[i].w * Calm * cos(T));
}
// Ripples cover all the water; they fade with distance so the horizon does not sparkle.
float Far = saturate((length(P - Camera) - 1500) / 9000);
const float3 Layers[3] = { float3(260, 7.5, 55), float3(105, 3.0, 40), float3(41, 0.9, 30) };
for (int j = 0; j < 3; j++) {
    float2 Drift = float2(j == 1 ? -0.8 : 0.7, j == 2 ? -0.9 : 0.5) * Layers[j].z * Time;
    float2 At = (P.xy + Drift) / Layers[j].x + j * 17.3;
    float Here = N.n(At);
    float2 Slope = float2(N.n(At + float2(0.12, 0)) - Here, N.n(At + float2(0, 0.12)) - Here) / 0.12;
    Normal.xy -= Slope * (Layers[j].y / Layers[j].x) * (1 - Far * (j == 0 ? 0.6 : 1.0)) * (1 + Storm);
}
return normalize(Normal);
""" % len(SWELL), 3, P=position, Time=time, Storm=storm,
            Camera=g.node(unreal.MaterialExpressionCameraPositionWS)), P.MP_NORMAL)

    foam = g.custom(NOISE + coast_hlsl(shape) + """
float Water = Coast - 320;
float Wash = sin(Time * 0.9 + A * 9) * 45 + sin(Time * 0.55 - A * 17) * 25;
float Band = saturate(1 - abs(R - Water - 40 - Wash) / (190 + Storm * 120));
float Lace = N.n(P.xy / 55 + Time * 0.35) * 0.6 + N.n(P.xy / 21 - Time * 0.6) * 0.4;
float Surf = saturate((Band + Lace - 1.05) * 2.2);
float Streaks = saturate((N.n(P.xy / 600 + Time * 0.12) * N.n(P.xy / 170 - Time * 0.2) - 0.55) * 4) * Storm * 0.6;
return saturate(Surf + Streaks * Lace);
""", 1, P=position, Time=time, Storm=storm)

    g.to(g.custom("return lerp(float3(0.004, 0.016, 0.02), float3(0.45, 0.5, 0.52), Foam);", 3, Foam=foam),
         P.MP_BASE_COLOR)
    g.to(g.custom("return lerp(0.07, 0.75, Foam);", 1, Foam=foam), P.MP_ROUGHNESS)
    g.to(g.constant(0.4), P.MP_SPECULAR)
    return g.finish()


def flame(folder):
    g = Graph(folder, "M_Flame", blend_mode=unreal.BlendMode.BLEND_ADDITIVE,
              shading_model=unreal.MaterialShadingModel.MSM_UNLIT, two_sided=True)
    color = g.custom(NOISE + """
float H = saturate(1 - UV.y);
float Along = (P.x + P.y) * 0.07;
float Lick = N.n(float2(Along, P.z * 0.055 - Time * 3.1)) * 0.65 + N.n(float2(Along * 2.3, P.z * 0.13 - Time * 5.7)) * 0.35;
float Side = abs(UV.x - 0.5 + (Lick - 0.5) * 0.3 * H) / ((1 - H) * 0.4 + 0.06);
float Body = saturate(1 - Side * Side) * saturate(1.15 - H * 1.2 + (Lick - 0.5) * 1.4) * smoothstep(0.0, 0.1, H);
float3 Hue = lerp(float3(1.0, 0.09, 0.005), float3(1.0, 0.62, 0.17), saturate(Body * 1.7 - H * 0.7));
return Hue * Body * Body * Intensity;
""", 3, UV=g.node(unreal.MaterialExpressionTextureCoordinate), P=g.world_position(),
        Time=g.node(unreal.MaterialExpressionTime), Intensity=g.scalar("Intensity", 3.6))
    g.to(color, P.MP_EMISSIVE_COLOR)
    return g.finish()


def rain(folder, weather, shape):
    """Falling streaks. Lit, so they flash in the torch beam and near the fires."""
    g = Graph(folder, "M_Rain", blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT, two_sided=True)
    rain_graph(g, weather, shape)
    return g.finish()


def rain_graph(g, weather, shape):
    uv = g.node(unreal.MaterialExpressionTextureCoordinate)
    data = g.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=1)
    amount = g.weather(weather, "Rain")
    g.to(g.custom("""
float Fallen = frac(Data.x - Time * 0.62);
float Top = 1 - UV.y;
float2 Wind = float2(190, 70);
return float3(Wind * (1 - Fallen) - Wind * Top * 0.045, (Fallen - Data.x) * 1600);
""", 3, UV=uv, Data=data, Time=g.node(unreal.MaterialExpressionTime)), P.MP_WORLD_POSITION_OFFSET)
    # No rain under the shed roof. The position includes the fall, so it is where the drop is drawn.
    dry = """
float2 At = P.xy - float2(%.1f, %.1f);
float Roof = %.1f + At.y * %.4f;
float Under = step(%.1f, At.x) * step(At.x, %.1f) * step(%.1f, At.y) * step(At.y, %.1f) * step(P.z, Roof);
""" % (shape.SHED[0], shape.SHED[1],
       shape.height(*shape.SHED) - shape.SHED_SINK + shape.ROOF_BACK, shape.ROOF_RISE,
       shape.ROOF_ACROSS[0], shape.ROOF_ACROSS[1], shape.ROOF_DEPTH[0], shape.ROOF_DEPTH[1])
    g.to(g.custom(dry + "return (1 - Under) * Rain * 0.33 * saturate(1 - abs(UV.x - 0.5) * 1.6)"
                  " * saturate(UV.y * (1 - UV.y) * 5);",
                  1, UV=uv, Rain=amount, P=g.node(unreal.MaterialExpressionWorldPosition)), P.MP_OPACITY)
    g.to(g.constant(0.65, 0.7, 0.8), P.MP_BASE_COLOR)
    g.to(g.constant(0.015, 0.022, 0.032), P.MP_EMISSIVE_COLOR)


def glowing(folder, name, color, glow, roughness=0.1, base=(0.02, 0.02, 0.02), **settings):
    g = Graph(folder, name, **settings)
    g.to(g.constant(*base), P.MP_BASE_COLOR)
    g.to(g.constant(roughness), P.MP_ROUGHNESS)
    g.to(g.custom("return Color * Glow;", 3, Color=g.vector("Color", color), Glow=g.scalar("Glow", glow)),
         P.MP_EMISSIVE_COLOR)
    return g.finish()


def drowned_skin(folder, textures):
    g = Graph(folder, "M_DrownedSkin", used_with_skeletal_mesh=True, two_sided=True)
    uv = g.node(unreal.MaterialExpressionTextureCoordinate, u_tiling=3.0, v_tiling=3.0)
    blotch = g.sample(textures("mossy_rock", "Diffuse"), "Diffuse", uv)
    bumps = g.sample(textures("mossy_rock", "nor_dx"), "nor_dx", uv)
    g.to(g.custom("float L = dot(C, float3(0.3, 0.6, 0.1)); return float3(0.011, 0.021, 0.018) * (0.3 + L * 5);",
                  3, C=(blotch, "RGB")), P.MP_BASE_COLOR)
    g.to(g.custom("return normalize(float3(Map.xy * 0.7, Map.z));", 3, Map=(bumps, "RGB")), P.MP_NORMAL)
    g.to(g.custom("return saturate(0.3 + C.g * 1.6);", 1, C=(blotch, "RGB")), P.MP_ROUGHNESS)
    g.to(g.constant(0.25), P.MP_SPECULAR)
    return g.finish()


def hide(folder, textures):
    """The drowned's skin as the game drives it: tinted per breed, glowing as it burns, then falling apart."""
    g = Graph(folder, "M_Hide", used_with_skeletal_mesh=True, two_sided=True, blend_mode=unreal.BlendMode.BLEND_MASKED)
    uv = g.node(unreal.MaterialExpressionTextureCoordinate, u_tiling=3.0, v_tiling=3.0)
    blotch = g.sample(textures("mossy_rock", "Diffuse"), "Diffuse", uv)
    bumps = g.sample(textures("mossy_rock", "nor_dx"), "nor_dx", uv)
    heat = g.scalar("Heat", 0.0)
    gone = g.scalar("Dissolve", 0.0)
    holes = NOISE + """
float2 A = UV * 3.1;
float V = N.n(A * 2.0) * 0.6 + N.n(A * 7.0) * 0.4;
"""
    g.to(g.custom("float L = dot(C, float3(0.3, 0.6, 0.1));"
                  " return float3(0.011, 0.021, 0.018) * (0.3 + L * 5) * Tint * (1 - Heat * 0.7);",
                  3, C=(blotch, "RGB"), Tint=g.vector("Tint", (1.0, 1.0, 1.0)), Heat=heat), P.MP_BASE_COLOR)
    g.to(g.custom(holes + """
float Cracks = pow(saturate(1 - abs(V - 0.5) * 5), 3);
float Edge = Gone > 0 ? saturate(1 - abs(V - Gone) * 9) : 0;
return float3(1.0, 0.22, 0.03) * (Cracks * Heat * 9 + Heat * Heat * 0.12 + Edge * 22);
""", 3, UV=uv, Heat=heat, Gone=gone), P.MP_EMISSIVE_COLOR)
    g.to(g.custom(holes + "return Gone <= 0 ? 1 : step(Gone, V);", 1, UV=uv, Gone=gone), P.MP_OPACITY_MASK)
    g.to(g.custom("return normalize(float3(Map.xy * 0.7, Map.z));", 3, Map=(bumps, "RGB")), P.MP_NORMAL)
    g.to(g.custom("return saturate(0.3 + C.g * 1.6);", 1, C=(blotch, "RGB")), P.MP_ROUGHNESS)
    g.to(g.constant(0.25), P.MP_SPECULAR)
    return g.finish()


def blaze(folder):
    """A flame of any colour: the red of a flare, the orange of burning fuel."""
    g = Graph(folder, "M_Blaze", blend_mode=unreal.BlendMode.BLEND_ADDITIVE,
              shading_model=unreal.MaterialShadingModel.MSM_UNLIT, two_sided=True)
    color = g.custom(NOISE + """
float H = saturate(1 - UV.y);
float Along = (P.x + P.y) * 0.07;
float Lick = N.n(float2(Along, P.z * 0.055 - Time * 4.3)) * 0.65 + N.n(float2(Along * 2.3, P.z * 0.13 - Time * 7.9)) * 0.35;
float Side = abs(UV.x - 0.5 + (Lick - 0.5) * 0.3 * H) / ((1 - H) * 0.4 + 0.06);
float Body = saturate(1 - Side * Side) * saturate(1.15 - H * 1.2 + (Lick - 0.5) * 1.4) * smoothstep(0.0, 0.1, H);
float3 Hue = lerp(Color, Color + float3(0.5, 0.45, 0.35), saturate(Body * 1.7 - H * 0.7));
return Hue * Body * Body * Intensity;
""", 3, UV=g.node(unreal.MaterialExpressionTextureCoordinate), P=g.world_position(),
        Time=g.node(unreal.MaterialExpressionTime), Color=g.vector("Color", (1.0, 0.08, 0.03)),
        Intensity=g.scalar("Intensity", 6.0))
    g.to(color, P.MP_EMISSIVE_COLOR)
    return g.finish()


def worn(folder, name, color, roughness, grain_cm, bump):
    """Cloth or leather: a flat colour broken up by noise, with a fine grain in the surface."""
    g = Graph(folder, name, two_sided=True)
    local = g.node(unreal.MaterialExpressionLocalPosition)
    g.to(g.custom(NOISE + """
float2 A = float2(P.x + P.z * 0.7, P.y - P.z * 0.4);
float Blotch = N.n(A / 6.0) * 0.6 + N.n(A / 1.7) * 0.4;
float Grain = N.n(A / %.3f);
return Color * (0.6 + 0.65 * Blotch) * (0.88 + 0.24 * Grain);
""" % grain_cm, 3, P=local, Color=g.vector("Color", color)), P.MP_BASE_COLOR)
    g.to(g.custom(NOISE + """
float2 A = float2(P.x + P.z * 0.7, P.y - P.z * 0.4);
return saturate(%.2f + (N.n(A / 3.0) - 0.5) * 0.3);
""" % roughness, 1, P=local), P.MP_ROUGHNESS)
    uv = g.node(unreal.MaterialExpressionTextureCoordinate)
    g.to(g.custom(NOISE + """
float2 At = UV * 90.0;
float Here = N.n(At);
float2 Slope = float2(N.n(At + float2(0.3, 0)) - Here, N.n(At + float2(0, 0.3)) - Here);
return normalize(float3(-Slope * %.2f, 1));
""" % bump, 3, UV=uv), P.MP_NORMAL)
    g.to(g.constant(0.35), P.MP_SPECULAR)
    return g.finish()


def mapped(folder, name, textures, source):
    """A modelled prop with maps of its own: colour, normal, and roughness (G) packed with metal (B)."""
    g = Graph(folder, name)
    color = g.sample(textures(source, "color"), "Diffuse")
    normal = g.sample(textures(source, "normal"), "nor_dx")
    packed = g.sample(textures(source, "rough_metal"), "Rough")
    g.to(color, P.MP_BASE_COLOR, "RGB")
    g.to(packed, P.MP_ROUGHNESS, "G")
    g.to(packed, P.MP_METALLIC, "B")
    g.to(normal, P.MP_NORMAL, "RGB")
    return g.finish()


def scan_master(folder, textures, weather):
    """One surface for every scanned model, so they ship with the game and get wet in the rain."""
    g = Graph(folder, "M_Scan", used_with_nanite=True, used_with_instanced_static_meshes=True)
    color = g.sample(textures("white_plaster_rough_02", "Diffuse"), "Diffuse", parameter="BaseColor")
    normal = g.sample(textures("white_plaster_rough_02", "nor_dx"), "nor_dx", parameter="Normal")
    packed = g.sample(textures("white_plaster_rough_02", "Rough"), "Rough", parameter="MetalRough")
    wet = g.weather(weather, "Wetness")
    g.to(g.custom("return C * lerp(1.0, 0.6, Wet);", 3, C=(color, "RGB"), Wet=wet), P.MP_BASE_COLOR)
    g.to(g.custom("return saturate(R * Scale) * lerp(1.0, 0.4, Wet);", 1,
                  R=(packed, "G"), Scale=g.scalar("RoughnessFactor", 1.0), Wet=wet), P.MP_ROUGHNESS)
    g.to(g.custom("return M * Scale;", 1, M=(packed, "B"), Scale=g.scalar("MetallicFactor", 0.0)), P.MP_METALLIC)
    g.to(normal, P.MP_NORMAL, "RGB")
    return g.finish()


def foliage(folder, name, diffuse, normal, weather):
    """Grass blades cut out of a black background, swaying in the wind."""
    g = Graph(folder, name, blend_mode=unreal.BlendMode.BLEND_MASKED, two_sided=True,
              shading_model=unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE,
              used_with_instanced_static_meshes=True)
    color = g.node(unreal.MaterialExpressionTextureSample, texture=diffuse,
                   sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    bumps = g.node(unreal.MaterialExpressionTextureSample, texture=normal,
                   sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    wet = g.weather(weather, "Wetness")
    g.to(g.custom("return C * float3(1.5, 1.35, 0.9) * lerp(1.0, 0.65, Wet);", 3, C=(color, "RGB"), Wet=wet),
         P.MP_BASE_COLOR)
    g.to(g.custom("return C * float3(0.8, 0.9, 0.35);", 3, C=(color, "RGB")), P.MP_SUBSURFACE_COLOR)
    g.to(g.custom("return saturate((max(C.r, max(C.g, C.b)) - 0.012) * 90);", 1, C=(color, "RGB")),
         P.MP_OPACITY_MASK)
    g.to(bumps, P.MP_NORMAL, "RGB")
    g.to(g.custom("return lerp(0.75, 0.35, Wet);", 1, Wet=wet), P.MP_ROUGHNESS)
    g.to(g.constant(0.25), P.MP_SPECULAR)
    g.to(g.custom("""
float Phase = Time * (1.7 + Storm * 2.0) + P.x * 0.011 + P.y * 0.017;
float Bend = saturate(Local.z / 18.0);
float2 Wind = float2(0.94, 0.34) * (sin(Phase) * 0.6 + sin(Phase * 2.3) * 0.25 + Storm * 1.2);
return float3(Wind * Bend * Bend * (2.2 + Storm * 4.0), 0);
""", 3, P=g.world_position(), Local=g.node(unreal.MaterialExpressionLocalPosition),
            Time=g.node(unreal.MaterialExpressionTime), Storm=g.weather(weather, "Storm")),
        P.MP_WORLD_POSITION_OFFSET)
    return g.finish()


def build(folder, texture_folder, shape):
    """Returns the material for every slot name used by the Blender models."""
    def textures(asset, kind):
        texture = library.load_asset("%s/%s_%s" % (texture_folder, asset, kind))
        if texture is None:
            raise RuntimeError("Missing texture %s %s" % (asset, kind))
        return texture

    weather = weather_collection(folder)
    pbr = surface(folder, textures, weather)

    def make(name, source, tint=(1, 1, 1), **scalars):
        return instance(folder, "MI_" + name, pbr, textures, source, tint, **scalars)

    unlit = unreal.MaterialShadingModel.MSM_UNLIT
    return {
        "Terrain": terrain(folder, textures, weather, shape),
        "Water": sea(folder, textures, weather, shape),
        "Stone": make("Stone", "rustic_stone_wall_02", (0.8, 0.8, 0.8)),
        "Plaster": make("Plaster", "white_plaster_rough_02", (1.45, 1.42, 1.36), Bleach=0.9),
        "PlasterRed": make("PlasterRed", "white_plaster_rough_02", (0.62, 0.06, 0.04), Bleach=0.9),
        "Wood": make("Wood", "weathered_planks", (0.45, 0.3, 0.22)),
        "Planks": make("Planks", "weathered_planks", (0.75, 0.7, 0.65)),
        "Metal": make("Metal", "rusty_painted_metal", (0.2, 0.2, 0.22), Metallic=0.65, RoughScale=0.9),
        "RoofMetal": make("RoofMetal", "rusty_painted_metal", (0.5, 0.07, 0.045), Metallic=0.3),
        "Glass": glowing(folder, "M_Glass", (1.0, 0.6, 0.25), 0.0, roughness=0.04, used_with_nanite=True),
        "Lens": glowing(folder, "M_Lens", (1.0, 0.82, 0.5), 0.0, base=(0.1, 0.09, 0.07)),
        "Flame": flame(folder),
        "Rain": rain(folder, weather, shape),
        "DrownedSkin": drowned_skin(folder, textures),
        "DrownedEyes": glowing(folder, "M_DrownedEyes", (0.6, 1.0, 0.75), 18.0,
                               shading_model=unlit, used_with_skeletal_mesh=True),
        # The keeper's own hands: leather gloves and a yellow oilskin.
        "Glove": worn(folder, "M_Glove", (0.095, 0.052, 0.026), 0.55, 0.35, 0.5),
        "Sleeve": worn(folder, "M_Oilskin", (0.42, 0.24, 0.016), 0.38, 0.5, 0.25),
        "SleeveTrim": worn(folder, "M_OilskinTrim", (0.12, 0.07, 0.012), 0.5, 0.4, 0.3),
        # The Marigold. Her lamps burn bright enough to be seen through the weather.
        "ShipHull": make("ShipHull", "rusty_painted_metal", (0.09, 0.03, 0.025), Metallic=0.2),
        "ShipDeck": make("ShipDeck", "weathered_planks", (0.4, 0.32, 0.25)),
        "ShipWhite": make("ShipWhite", "white_plaster_rough_02", (0.7, 0.68, 0.62), Bleach=0.9),
        "ShipFunnel": make("ShipFunnel", "rusty_painted_metal", (0.45, 0.07, 0.03), Metallic=0.2),
        "ShipLights": glowing(folder, "M_ShipLights", (1.0, 0.66, 0.3), 45.0, shading_model=unlit),
        "Cable": worn(folder, "M_Cable", (0.012, 0.012, 0.012), 0.5, 0.6, 0.2),
        "FuseLamp": glowing(folder, "M_FuseLamp", (0.1, 1.0, 0.25), 0.0),
        "FlareGun": mapped(folder, "M_FlareGun", textures, "flare_gun"),
        # Not slots of any model: the game puts these on at run time.
        "Hide": hide(folder, textures),
        "Blaze": blaze(folder),
    }
