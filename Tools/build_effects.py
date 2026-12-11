"""Imports the explosion and fire flipbooks and the 3D noise and builds the effect materials.

Run it through Tools/rebuild_art.ps1 (-Only effects rebuilds just these). Everything lands in
/Game/KeepersLight/Art/Effects, which the script expects to find empty.

Everything is driven through custom primitive data, so the game needs no dynamic material
instances (the fire round a body is the exception: it is told where the bones are):
    0 frame   1 fade   2 brightness   3 phase   4-7 colour   8-11 second colour
    12-15 shape of a volume   16-19 where it stands

Sparks, glows and the explosion are flat sprites. Fire and smoke are not: a plain box only says
which pixels to shade, and for each of them the view ray is marched through a volume. Smoke is
computed on the spot from a block of 3D noise (Tools/make_noise.py); the flames of a fire on the
ground are read from the simulated flipbook and broken up with the same noise.
"""
import os
import sys

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import materials  # noqa: E402
from materials import NOISE, P, Graph  # noqa: E402

FOLDER = "/Game/KeepersLight/Art/Effects"
SOURCE = os.path.join(HERE, "blender", "sources")

tools = unreal.AssetToolsHelpers.get_asset_tools()
library = unreal.EditorAssetLibrary
UNLIT = unreal.MaterialShadingModel.MSM_UNLIT

# The colour a flame has at each heat, shared by everything that burns.
RAMP = """
struct FRamp {
    float3 c(float H) {
        float3 R = lerp(float3(0, 0, 0), float3(0.09, 0.004, 0), saturate(H / 0.1));
        R = lerp(R, float3(0.55, 0.05, 0.004), saturate((H - 0.1) / 0.2));
        R = lerp(R, float3(1.5, 0.35, 0.03), saturate((H - 0.3) / 0.25));
        R = lerp(R, float3(3.0, 1.3, 0.25), saturate((H - 0.55) / 0.25));
        R = lerp(R, float3(4.5, 3.2, 1.4), saturate((H - 0.8) / 0.2));
        return R;
    }
} Ramp;
"""


def texture(name):
    path = FOLDER + "/T_" + name
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", os.path.join(SOURCE, "vfx_%s.png" % name.lower()))
    task.set_editor_property("destination_path", FOLDER)
    task.set_editor_property("destination_name", "T_" + name)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", True)
    tools.import_asset_tasks([task])
    result = library.load_asset(path)
    if result is None:
        raise RuntimeError("Could not import " + path)
    result.set_editor_property("srgb", False)
    result.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_BC7)
    result.set_editor_property("address_x", unreal.TextureAddress.TA_CLAMP)
    result.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
    result.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_EFFECTS)
    library.save_loaded_asset(result)
    return result


def noise_block():
    """The 64 x 64 x 64 noise as a real volume texture, made from its sheet of slices."""
    sheet = FOLDER + "/T_NoiseSheet"
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", os.path.join(SOURCE, "vfx_noise.png"))
    task.set_editor_property("destination_path", FOLDER)
    task.set_editor_property("destination_name", "T_NoiseSheet")
    task.set_editor_property("automated", True)
    tools.import_asset_tasks([task])
    flat = library.load_asset(sheet)
    if flat is None:
        raise RuntimeError("Could not import " + sheet)
    flat.set_editor_property("srgb", False)
    flat.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_VECTOR_DISPLACEMENTMAP)
    flat.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    library.save_loaded_asset(flat)
    block = tools.create_asset("VT_Noise", FOLDER, unreal.VolumeTexture, unreal.VolumeTextureFactory())
    block.set_editor_property("srgb", False)
    # Uncompressed: block compression shows as flecks once the shaders sharpen the noise.
    block.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_VECTOR_DISPLACEMENTMAP)
    block.set_editor_property("source2d_texture", flat)
    block.set_editor_property("source2d_tile_size_x", 64)
    block.set_editor_property("source2d_tile_size_y", 64)
    library.save_loaded_asset(block)
    return block


def data(g, name, index, default):
    return g.node(unreal.MaterialExpressionScalarParameter, parameter_name=name, default_value=default,
                  use_custom_primitive_data=True, primitive_data_index=index)


def data_colour(g, name, index, colour):
    return g.node(unreal.MaterialExpressionVectorParameter, parameter_name=name,
                  default_value=unreal.LinearColor(*colour, 1.0),
                  use_custom_primitive_data=True, primitive_data_index=index)


def softness(g, distance, near=120.0):
    """One where the sprite is clear of the scenery and of the camera, fading to nothing at both."""
    fade = g.node(unreal.MaterialExpressionDepthFade, fade_distance_default=distance, opacity_default=1.0)
    return g.custom("return Far * saturate((Depth - 20.0) / %.1f);" % near, 1,
                    Far=fade, Depth=g.node(unreal.MaterialExpressionPixelDepth))


def sprite(name, **settings):
    base = dict(shading_model=UNLIT, two_sided=True)
    base.update(settings)
    return Graph(FOLDER, name, **base)


def burst(atlas):
    """One pass through the explosion flipbook, premultiplied so fire adds and smoke hides."""
    g = sprite("M_Burst", blend_mode=unreal.BlendMode.BLEND_ALPHA_COMPOSITE)
    sample = g.custom("""
float F = clamp(Frame, 0.0, 63.0);
float F0 = floor(F), F1 = min(F0 + 1, 63.0);
float2 U0 = (UV + float2(fmod(F0, 8.0), floor(F0 / 8.0))) / 8.0;
float2 U1 = (UV + float2(fmod(F1, 8.0), floor(F1 / 8.0))) / 8.0;
return lerp(Texture2DSample(Atlas, AtlasSampler, U0), Texture2DSample(Atlas, AtlasSampler, U1), F - F0);
""", 4, UV=g.node(unreal.MaterialExpressionTextureCoordinate), Frame=data(g, "Frame", 0, 0.0),
                      Atlas=g.node(unreal.MaterialExpressionTextureObjectParameter, parameter_name="Atlas",
                                   texture=atlas, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR))
    soft = softness(g, 90.0)
    fade = data(g, "Fade", 1, 1.0)
    g.to(g.custom(RAMP + """
float3 Fire = Ramp.c(saturate(S.r * S.r * 1.15)) * Bright;
float3 Smoke = Tint.rgb * (S.g * 1.4 + S.a * 0.35) + Under.rgb * S.a * (1 - S.g);
return (Fire + Smoke) * Fade * Soft;
""", 3, S=sample, Bright=data(g, "Brightness", 2, 1.0), Tint=data_colour(g, "Colour", 4, (0.05, 0.045, 0.045)),
                  Under=data_colour(g, "Second", 8, (0.0, 0.0, 0.0)), Fade=fade, Soft=soft), P.MP_EMISSIVE_COLOR)
    g.to(g.custom("return saturate(S.a * Fade * Soft);", 1, S=sample, Fade=fade, Soft=soft), P.MP_OPACITY)
    return g.finish()


def four(g, parameter):
    """All four numbers of a vector parameter; its first output carries only three."""
    joined = g.node(unreal.MaterialExpressionAppendVector)
    g.link(parameter, joined, "A")
    g.link(parameter, joined, "B", "A")
    return joined


def noise_object(g, block):
    return g.node(unreal.MaterialExpressionTextureObjectParameter, parameter_name="Noise", texture=block,
                  sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)


def volume(g, code, block, **inputs):
    """Wires a marching shader that returns premultiplied colour and opacity."""
    inputs.update(P=g.world_position(), Camera=g.node(unreal.MaterialExpressionCameraPositionWS),
                  SceneDepth=g.node(unreal.MaterialExpressionSceneDepth), Time=g.node(unreal.MaterialExpressionTime),
                  Side=g.node(unreal.MaterialExpressionTwoSidedSign), Noise=noise_object(g, block))
    march = g.custom(RAMP + HEAD + code, 4, **inputs)
    for channels, target in ((dict(r=True, g=True, b=True, a=False), P.MP_EMISSIVE_COLOR),
                             (dict(r=False, g=False, b=False, a=True), P.MP_OPACITY)):
        mask = g.node(unreal.MaterialExpressionComponentMask, **channels)
        g.link(march, mask)
        g.to(mask, target)
    return g.finish()


def marched(name):
    # Only the far side of the box is shaded, with no depth test, so that the camera may stand
    # inside it; the march stops at the scenery by itself.
    return sprite(name, blend_mode=unreal.BlendMode.BLEND_ALPHA_COMPOSITE, disable_depth_test=True)


# The view ray, where the scenery cuts it off, and a dither. A whole step of dither shows as a
# screen door on the thin parts of a flame, so it moves only a third of a step.
HEAD = """
if (Side > 0) return float4(0, 0, 0, 0);
float3 D = normalize(P - Camera);
float Behind = SceneDepth / max(dot(D, View.ViewForward), 0.05);
float Jitter = 0.35 + 0.3 * frac(52.9829189 * frac(dot(Parameters.SvPosition.xy + View.StateFrameIndexMod8 * 5.588, float2(0.06711056, 0.00583715))));
float3 Safe = float3(abs(D.x) < 1e-5 ? 1e-5 : D.x, abs(D.y) < 1e-5 ? 1e-5 : D.y, abs(D.z) < 1e-5 ? 1e-5 : D.z);
"""


def flame(block, atlas):
    """Fire standing on a round patch of ground: a barrel's mouth, spilled spirit, a flare.

    The motion is a real gas flow, simulated in Blender (Tools/blender/build_vfx.py) and played back
    as a flipbook. A few of its flames stand on the burning ground, each facing the viewer and a
    little out of step with the others; the shader reads them as a volume and shapes it with noise."""
    g = marched("M_Flame")
    code = """
float Radius = Shape.x, Height = max(Shape.y, 1.0);
float Wide = saturate((Radius - 35.0) / 90.0);
float Wall = Radius * 1.25 + Height * 0.62;
float Lid = Height * 1.7;
float3 O = Camera - Shape2.xyz;

float3 A = (float3(-Wall, -Wall, -8.0) - O) / Safe, B = (float3(Wall, Wall, Lid) - O) / Safe;
float3 Mn = min(A, B), Mx = max(A, B);
float Near = max(max(Mn.x, Mn.y), max(Mn.z, 0.0)), Far = min(min(Mx.x, Mx.y), Mx.z);
float Ca = dot(D.xy, D.xy), Cb = dot(O.xy, D.xy), Cc = dot(O.xy, O.xy) - Wall * Wall;
float Disc = Cb * Cb - Ca * Cc;
if (Disc <= 0.0) return float4(0, 0, 0, 0);
Ca = max(Ca, 1e-6);
Near = max(Near, (-Cb - sqrt(Disc)) / Ca);
Far = min(min(Far, (-Cb + sqrt(Disc)) / Ca), Behind);
if (Far <= Near) return float4(0, 0, 0, 0);

int Count = (int)clamp(ceil((Far - Near) / (Height / 24.0)), 20.0, 64.0);
float Step = (Far - Near) / Count;
float3 Seed = frac(Phase * float3(7.31, 3.77, 5.13));
float Eddy = min(Radius * 2.2 + Height * 0.25, Height * 0.95 + 15.0);
float Tile = Eddy * 0.52;
float Lod = max(log2(max(Step * 64.0 / Tile, 1.0)) - 1.6, 0.0);

// A spiral of flames covers the burning ground, tall in the middle and low round the edge, as many
// as it takes to fill it. Each is a flat picture of the simulation turned to face the camera.
int Tongues = (int)clamp(floor(2.0 + Radius / 14.0), 2.0, 10.0);
float2 Flat = normalize(-O.xy + float2(1e-3, 0));
float2 Right = float2(-Flat.y, Flat.x);
float Dist = max(length(O), 60.0);
float4 Tg[10];
float Wu[10];
[unroll] for (int k = 0; k < 10; k++) {
    float H1 = frac(sin((k + 1.0 + Seed.x * 13.0) * 12.9898) * 43758.5453);
    float H2 = frac(sin((k + 1.0 + Seed.y * 17.0) * 78.233) * 43758.5453);
    float H3 = frac(sin((k + 1.0 + Seed.z * 19.0) * 39.346) * 43758.5453);
    float Reach = Tongues > 1 ? sqrt((float)k / (Tongues - 1)) : 0.0;
    float Turn = k * 2.399 + (H1 - 0.5);
    // Over a barrel's mouth the flames huddle together; on open ground they spread out.
    float Crowd = lerp(0.4, 1.0, Wide);
    float2 Jig = float2(cos(6.2832 * H2), sin(6.2832 * H2)) * sqrt(H3) * (k == 0 ? 0.0 : Radius * 0.2 * Crowd);
    float Size = k == 0 ? 1.1 : lerp(0.55, 1.15, H3) * (1.0 - 0.4 * Reach * (Tongues > 6 ? 1.0 : 0.0));
    float Pic = Height * 1.45 * Size;
    Tg[k] = float4(float2(cos(Turn), sin(Turn)) * Radius * Reach * Crowd + Jig, Pic, frac(Phase * 3.7 + k * 0.618 + H1 * 0.2));
    // Its foot is 0.39 of the picture wide; a small fire is squeezed to stand about its own mouth.
    Wu[k] = Pic * clamp(2.2 * Radius / (0.39 * Pic), 0.5, 1.0);
}
float Pixels = Height * 1.45 * 0.5 * View.ViewSizeAndInvSize.y * View.ViewToClip[1][1] / Dist;
float Blur = clamp(log2(256.0 / max(Pixels, 1.0)), 0.0, 3.0);

float3 Sum = 0;
float Through = 1;
[loop] for (int i = 0; i < Count && Through > 0.03; i++) {
    float3 X = O + D * (Near + (i + Jitter) * Step);
    float Edge = smoothstep(Wall, Wall * 0.72, max(abs(X.x), abs(X.y))) * smoothstep(Lid, Lid * 0.9, X.z)
        * saturate((X.z + 6.0) / 10.0);
    if (Edge <= 0.0) continue;
    float Tau = 0, Warm = 0;
    [loop] for (int j = 0; j < Tongues; j++) {
        float2 Rel = X.xy - Tg[j].xy;
        float Pic = Tg[j].z, Broad = Wu[j];
        float U = 0.5 + dot(Rel, Right) * ((j & 1) ? -1.0 : 1.0) / Broad;
        float V = (X.z + 0.08 * Pic) / Pic;
        float Deep = dot(Rel, Flat);
        float Body = 1.0 - Deep * Deep / (Broad * Broad * 0.09);
        if (U <= 0.0 || U >= 1.0 || V <= 0.0 || V >= 1.0 || Body <= 0.0) continue;
        float Frame = frac(Time * 0.46875 + Tg[j].w) * 64.0;
        float F0 = floor(Frame), F1 = fmod(F0 + 1.0, 64.0);
        float2 T = float2(U, 1.0 - V);
        float4 S = lerp(Texture2DSampleLevel(Fire, FireSampler, (T + float2(fmod(F0, 8.0), floor(F0 / 8.0))) / 8.0, Blur),
                        Texture2DSampleLevel(Fire, FireSampler, (T + float2(fmod(F1, 8.0), floor(F1 / 8.0))) / 8.0, Blur), Frame - F0);
        float Hot = saturate(S.r * S.r * 1.1);
        float Weight = saturate(Hot * 1.3 + S.a * 0.25) * Body * 1.9 / Broad;
        Tau += Weight;
        Warm += Weight * Hot;
    }
    if (Tau < 0.0006) continue;
    float Up = saturate(X.z / (Height * 1.2));
    // The simulation gives the shape and the flow; noise carried up with it breaks the surface.
    float3 Qd = float3(X.xy, X.z - Time * Height * 0.75) / Tile + Seed * 1.7;
    float4 N = Texture3DSampleLevel(Noise, NoiseSampler, Qd, Lod + 1.0 * Up);
    float Grain = N.r * 0.55 + 0.125 + N.a * 0.2;
    // Spilled spirit burns in patches, with bare ground between.
    float Patch = Wide > 0.0 ? Texture3DSampleLevel(Noise, NoiseSampler, float3(X.xy / (Height * 1.5), Time * 0.06) + Seed * 0.61, 0).g : 0.62;
    // A small fire comes out of a mouth: down low it must not bulge past it and hang over the rim.
    float Neck = Radius * 1.05 + max(X.z, 0.0) * 0.55;
    float Mouth = max(saturate((Neck - length(X.xy)) / (Radius * 0.3)), Wide);
    Tau *= saturate(1.0 + (Grain - 0.52) * 1.5 * (0.35 + 0.65 * Up) + (Patch - 0.62) * 2.2 * Wide) * Edge * Mouth;
    float Heat = saturate(Warm / Tau + (Grain - 0.52) * 0.5);
    float3 Light = lerp(Ramp.c(Heat), Dye.rgb * Heat * 3.5 + Heat * Heat * Heat * 2.5, Recolour);
    float Take = 1.0 - exp(-Tau * Step);
    Sum += Through * Take * Light;
    Through *= 1.0 - Take * 0.45;
}
return float4(Sum * Bright * (1.0 - 0.3 * Wide) * Fade, (1.0 - Through) * Fade * 0.8);
"""
    # Shape is the radius and the height; Shape2 the middle of the burning ground.
    return volume(g, code, block, Shape=four(g, data_colour(g, "Shape", 12, (20.0, 100.0, 0.0))),
                  Shape2=data_colour(g, "Base", 16, (0.0, 0.0, 0.0)),
                  Fire=g.node(unreal.MaterialExpressionTextureObjectParameter, parameter_name="Fire", texture=atlas,
                              sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR),
                  Dye=data_colour(g, "Colour", 4, (0.0, 0.0, 0.0)), Recolour=data(g, "Recolour", 0, 0.0),
                  Fade=data(g, "Fade", 1, 1.0), Bright=data(g, "Brightness", 2, 1.0), Phase=data(g, "Phase", 3, 0.0))


BONES = 12


def blaze(block):
    """Fire wrapped round a body. The game hands it the bones as capsules: A is one end and the
    thickness, B the other end."""
    g = marched("M_Blaze")
    code = """
float3 Mid = Box.xyz, Half = HalfBox.xyz;
float Scale = Box.w, Vigour = HalfBox.w;
float3 O = Camera - Mid;
float3 A = (-Half - O) / Safe, B = (Half - O) / Safe;
float3 Mn = min(A, B), Mx = max(A, B);
float Near = max(max(Mn.x, Mn.y), max(Mn.z, 0.0)), Far = min(min(min(Mx.x, Mx.y), Mx.z), Behind);
if (Far <= Near) return float4(0, 0, 0, 0);

float4 CA[BONES] = { LIST_A };
float3 CB[BONES] = { LIST_B };
float Thick = 8.0 * Scale * (0.65 + 0.35 * Vigour);
float Stretch = 3.4 * (0.6 + 0.4 * Vigour);
float Eddy = 62.0 * Scale;
float Rise = Time * 105.0 * Scale / Eddy;
float Tile = Eddy * 0.62;
float Wide = 8.0 * Scale;

int Count = (int)clamp(ceil((Far - Near) / (4.0 * Scale)), 16.0, 56.0);
float Step = (Far - Near) / Count;
float Lod = max(log2(max(Step * 64.0 / Tile, 1.0)) - 1.6, 0.0);
float3 Seed = frac(Phase * float3(7.31, 3.77, 5.13));

float3 Sum = 0;
float Through = 1;
[loop] for (int i = 0; i < Count && Through > 0.05; i++) {
    float3 X = Camera + D * (Near + (i + Jitter) * Step);
    float3 Room = Half - abs(X - Mid);
    float Edge = saturate(min(Room.x, Room.y) / Wide) * saturate(Room.z / (Half.z * 0.18));
    float3 W = Texture3DSampleLevel(Noise, NoiseSampler, X / Eddy * float3(0.9, 0.9, 0.6) + Seed - float3(0, 0, 0.5 * Rise), 0).rgb - 0.5;
    float3 Q = X + W * float3(15.0, 15.0, 12.0) * Scale;
    // How deep inside the flame of the nearest limb, and how far above that limb.
    float Best = -9.0, Over = 0.0;
    [loop] for (int k = 0; k < BONES; k++) {
        float3 From = CA[k].xyz, Along = CB[k] - From;
        float3 V = Q - (From + Along * saturate(dot(Q - From, Along) / max(dot(Along, Along), 0.01)));
        float Above = max(V.z, 0.0);
        V.xy += Drift.xy * Above;
        if (V.z > 0.0) V.z /= Stretch;
        float E = 1.0 - (length(V) - CA[k].w) / Thick;
        if (E > Best) { Best = E; Over = Above / (Thick * Stretch); }
    }
    // Step over the empty air round the body.
    if (Best <= -0.25) { i += (int)((-0.25 - Best) * Thick * 0.5 / Step); continue; }
    if (Edge <= 0.0) continue;
    float High = saturate(Over * 1.2);
    float3 Qd = Q * float3(1.0, 1.0, 0.32) / Tile;
    float4 N = Texture3DSampleLevel(Noise, NoiseSampler, Qd + Seed * 1.7 - float3(0, 0, Rise * 0.7), Lod + 0.7 * High);
    float4 M = Texture3DSampleLevel(Noise, NoiseSampler, Qd * 2.2 + Seed * 3.1 - float3(0, 0, Rise * 1.7), Lod + 0.8 + 0.8 * High);
    float Detail = N.r * 0.55 + M.g * 0.3 + N.a * 0.15;
    // Tongues lick up off the limbs and pinch off, about three times a second.
    float Pulse = sin(6.2832 * ((Q.z - Time * 130.0 * Scale) / (48.0 * Scale) + (Detail - 0.6) * 2.0));
    float F = min(Best, 1.0) * 0.45 + (Detail - 0.64 + 0.04 * (Vigour - 1.0)) * 3.1 - Over * 0.2 + 0.42 * Pulse * saturate(Over * 2.0);
    // Thin where it lies on the skin, so that the drowned still shows; full where it has risen off.
    float Density = smoothstep(0.0, 0.42, F) * smoothstep(-0.25, 0.45, Best) * (0.38 + 0.62 * smoothstep(0.03, 0.4, Over)) * Edge;
    if (Density <= 0.001) continue;
    float Heat = saturate(F * 0.7 + 0.37 - Over * 0.16);
    float Take = 1.0 - exp(-Density * 0.075 / Scale * Step);
    Sum += Through * Take * Ramp.c(Heat);
    Through *= 1.0 - Take * 0.45;
}
return float4(Sum * Bright * Fade, (1.0 - Through) * Fade * 0.7);
""".replace("BONES", str(BONES))
    code = code.replace("LIST_A", ", ".join("A%d" % i for i in range(BONES)))
    code = code.replace("LIST_B", ", ".join("B%d" % i for i in range(BONES)))
    bones = {}
    for i in range(BONES):
        bones["A%d" % i] = four(g, g.vector("A%d" % i, (0.0, 0.0, 0.0)))
        bones["B%d" % i] = g.vector("B%d" % i, (0.0, 0.0, 0.0))
    return volume(g, code, block, Box=four(g, g.vector("Box", (0.0, 0.0, 0.0))),
                  HalfBox=four(g, g.vector("HalfBox", (100.0, 100.0, 150.0))), Drift=g.vector("Drift", (0.0, 0.0, 0.0)),
                  Fade=g.scalar("Fade", 1.0), Bright=g.scalar("Brightness", 1.0), Phase=g.scalar("Phase", 0.0), **bones)


def plume(block):
    """The column of smoke over a fire that stays put, leaning with the wind and spreading as it
    climbs. Colour is the light from the sky, Second the glow of the fire underneath."""
    g = marched("M_Plume")
    code = """
float Foot = Shape.x, Tall = max(Shape.y, 1.0);
float2 Lean = Shape.zw;
float Spread = 0.2;
float3 O = Camera - Base.xyz;
float Top = Foot + Spread * Tall;
float3 Lo = float3(min(0.0, Lean.x * Tall) - Top * 1.35, min(0.0, Lean.y * Tall) - Top * 1.35, 0.0);
float3 Hi = float3(max(0.0, Lean.x * Tall) + Top * 1.35, max(0.0, Lean.y * Tall) + Top * 1.35, Tall);
float3 A = (Lo - O) / Safe, B = (Hi - O) / Safe;
float3 Mn = min(A, B), Mx = max(A, B);
float Near = max(max(Mn.x, Mn.y), max(Mn.z, 0.0)), Far = min(min(min(Mx.x, Mx.y), Mx.z), Behind);
if (Far <= Near) return float4(0, 0, 0, 0);

const int Count = 28;
float Step = (Far - Near) / Count;
float3 Seed = frac(Phase * float3(7.31, 3.77, 5.13));
float3 Sky = normalize(float3(0.63, -0.53, 1.0));
float3 Sum = 0;
float Through = 1;
[loop] for (int i = 0; i < Count && Through > 0.05; i++) {
    float3 X = O + D * (Near + (i + Jitter) * Step);
    float Z = X.z;
    float Wide = Foot + Spread * Z;
    float2 Off = (X.xy - Lean * Z) / Wide;
    if (dot(Off, Off) > 2.6 || Z < 0.0) continue;
    // Measured in the column's own width, so the billows grow as they rise.
    float Climb = log(1.0 + Spread * Z / Foot) / Spread;
    float3 Q = float3(Off, Climb - Time * 0.6) * 0.34 + Seed;
    float3 W = Texture3DSampleLevel(Noise, NoiseSampler, Q * 0.6 - float3(0, 0, Time * 0.02), 1).rgb - 0.5;
    Q += W * 0.35;
    float4 N = Texture3DSampleLevel(Noise, NoiseSampler, Q, 0.5);
    float Shell = 1.0 - length(Off + W.xy * 0.9);
    float Lumps = (N.a - 0.52) * 1.9 + (N.r - 0.5) * 0.9;
    float Ends = smoothstep(0.0, Tall * 0.12, Z) * smoothstep(Tall, Tall * 0.35, Z);
    float Density = smoothstep(0.0, 0.55, Shell + Lumps - 0.1) * Ends;
    if (Density <= 0.002) continue;
    float4 Lit = Texture3DSampleLevel(Noise, NoiseSampler, Q + Sky * float3(0.16, 0.16, 0.1), 1.5);
    float Open = saturate(0.55 - (Lit.a - 0.5) * 2.2 - (Lit.r - 0.5));
    float3 Shade = Colour.rgb * (0.35 + 1.5 * Open)
        + Under.rgb * exp(-Z / (Tall * 0.17)) * (1.2 - Open);
    float Take = 1.0 - exp(-Density * Step / Wide * 1.35);
    Sum += Through * Take * Shade;
    Through *= 1.0 - Take;
}
return float4(Sum * Fade, (1.0 - Through) * Fade);
"""
    # Shape is the width at the foot, the height and the lean with the wind.
    return volume(g, code, block, Shape=four(g, data_colour(g, "Shape", 12, (30.0, 400.0, 0.4))),
                  Base=data_colour(g, "Base", 16, (0.0, 0.0, 0.0)),
                  Colour=data_colour(g, "Colour", 4, (0.05, 0.05, 0.055)),
                  Under=data_colour(g, "Second", 8, (0.0, 0.0, 0.0)), Fade=data(g, "Fade", 1, 1.0),
                  Phase=data(g, "Phase", 3, 0.0))


def smoke(block):
    """One billow of smoke or dust: a lumpy ball that churns as it ages. Colour is the light on
    it, Second the glow of a fire underneath."""
    g = marched("M_Smoke")
    code = """
float Radius = max(Shape.x, 1.0), Squash = max(Shape.y, 0.05);
float3 O = Camera - Shape2.xyz;
float3 Flat = float3(1.0, 1.0, 1.0 / Squash);
float3 So = O * Flat, Sd = D * Flat;
float A = dot(Sd, Sd), B = dot(So, Sd), C = dot(So, So) - Radius * Radius;
float Disc = B * B - A * C;
if (Disc <= 0.0) return float4(0, 0, 0, 0);
float Near = max((-B - sqrt(Disc)) / A, 0.0), Far = min((-B + sqrt(Disc)) / A, Behind);
if (Far <= Near) return float4(0, 0, 0, 0);

const int Count = 14;
float Step = (Far - Near) / Count;
float3 Seed = frac(Phase * float3(7.31, 3.77, 5.13));
float3 Sky = normalize(float3(0.63, -0.53, 1.0));
float3 Sum = 0;
float Through = 1;
[loop] for (int i = 0; i < Count && Through > 0.05; i++) {
    float3 U = (So + Sd * (Near + (i + Jitter) * Step)) / Radius;
    float3 Q = U * 0.36 + Seed - float3(0, 0, Age * 0.09);
    float3 W = Texture3DSampleLevel(Noise, NoiseSampler, Q * 0.7 + Age * 0.025, 1).rgb - 0.5;
    float4 N = Texture3DSampleLevel(Noise, NoiseSampler, Q + W * 0.3, 0.5);
    float Round = 1.0 - length(U + W * 0.55);
    float Density = smoothstep(0.0, 0.45, Round * 1.15 + (N.a - 0.55) * 1.7 + (N.r - 0.5) * 0.9)
        * saturate((1.0 - length(U)) * 3.5);
    if (Density <= 0.002) continue;
    float4 Lit = Texture3DSampleLevel(Noise, NoiseSampler, Q + W * 0.3 + Sky * 0.12, 1.5);
    float Open = saturate(0.5 - (Lit.a - 0.52) * 2.4 - (Lit.r - 0.5) + U.z * 0.25);
    float3 Shade = Colour.rgb * (0.35 + 1.5 * Open)
        + Under.rgb * saturate(0.6 - U.z * 0.8) * (1.25 - Open);
    float Take = 1.0 - exp(-Density * Step * sqrt(A) / Radius * 2.6);
    Sum += Through * Take * Shade;
    Through *= 1.0 - Take;
}
// Thins away before the camera walks into it.
float Close = saturate((length(O) - Radius * 0.35) / (Radius * 0.9 + 60.0));
return float4(Sum * Fade * Close, (1.0 - Through) * Fade * Close);
"""
    # Shape is the radius and how flat the ball is; Shape2 its middle.
    return volume(g, code, block, Shape=four(g, data_colour(g, "Shape", 12, (100.0, 1.0, 0.0))),
                  Shape2=data_colour(g, "Base", 16, (0.0, 0.0, 0.0)), Age=data(g, "Frame", 0, 0.0),
                  Colour=data_colour(g, "Colour", 4, (0.05, 0.05, 0.055)),
                  Under=data_colour(g, "Second", 8, (0.0, 0.0, 0.0)), Fade=data(g, "Fade", 1, 1.0),
                  Phase=data(g, "Phase", 3, 0.0))


def spark():
    """A streak of light, bright at its leading end (the top of the sprite)."""
    g = sprite("M_Spark", blend_mode=unreal.BlendMode.BLEND_ADDITIVE)
    g.to(g.custom("""
float X = (UV.x - 0.5) * 2;
float Y = (UV.y - 0.5) * 2;
float Body = exp(-X * X * 5.0) * saturate(1 - Y * Y) * lerp(1.0, 0.15, UV.y);
return Colour.rgb * Body * Bright * Fade;
""", 3, UV=g.node(unreal.MaterialExpressionTextureCoordinate), Colour=data_colour(g, "Colour", 4, (1.0, 0.45, 0.1)),
                  Bright=data(g, "Brightness", 2, 6.0), Fade=data(g, "Fade", 1, 1.0)), P.MP_EMISSIVE_COLOR)
    return g.finish()


def glow():
    """A round halo; with Streak above zero it also throws the long flare of a lens."""
    g = sprite("M_Glow", blend_mode=unreal.BlendMode.BLEND_ADDITIVE)
    g.to(g.custom("""
float2 At = (UV - 0.5) * 2;
float D = length(At);
float Halo = exp(-D * D * 22.0) + 0.18 * pow(saturate(1 - D), 3.0);
float Line = exp(-abs(At.y) * 70.0) * pow(saturate(1 - abs(At.x)), 2.5) * Streak;
return Colour.rgb * (Halo + Line * 0.6) * Bright * Fade;
""", 3, UV=g.node(unreal.MaterialExpressionTextureCoordinate), Colour=data_colour(g, "Colour", 4, (1.0, 0.85, 0.6)),
                  Streak=data(g, "Streak", 0, 0.0), Bright=data(g, "Brightness", 2, 1.0),
                  Fade=g.custom("return F * saturate((Depth - 30.0) / 300.0);", 1,
                                F=data(g, "Fade", 1, 1.0), Depth=g.node(unreal.MaterialExpressionPixelDepth))),
         P.MP_EMISSIVE_COLOR)
    return g.finish()


def scorch():
    """The black star a blast leaves on the ground, with embers that die in it."""
    g = Graph(FOLDER, "M_Scorch", material_domain=unreal.MaterialDomain.MD_DEFERRED_DECAL)
    # Set after the domain: changing the domain puts the blend mode back to opaque.
    g.material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    shape = NOISE + """
float2 At = (UV - 0.5) * 2;
float D = length(At);
float A = atan2(At.y, At.x);
float Rays = N.n(float2(A * 9.0, 1.3)) * 0.35 + N.n(float2(A * 23.0, 5.1)) * 0.15;
float Grain = N.n(At * 7.0) * 0.6 + N.n(At * 23.0) * 0.4;
float Burnt = saturate((1.0 - D - Rays * D * 0.9 + (Grain - 0.5) * 0.45) * 2.2);
"""
    uv = g.node(unreal.MaterialExpressionTextureCoordinate)
    fade = g.scalar("Fade", 1.0)
    g.to(g.constant(0.006, 0.005, 0.004), P.MP_BASE_COLOR)
    g.to(g.constant(0.85), P.MP_ROUGHNESS)
    g.to(g.custom(shape + "return Burnt * 0.9 * Fade;", 1, UV=uv, Fade=fade), P.MP_OPACITY)
    g.to(g.custom(shape + """
float Hot = saturate((N.n(At * 13.0 + 3.0) * N.n(At * 31.0) - 0.42) * 6.0) * Burnt;
float Breathe = 0.65 + 0.35 * sin(Time * 6.0 + Grain * 40.0);
return float3(1.0, 0.2, 0.02) * Hot * Ember * Breathe * 5.0;
""", 3, UV=uv, Ember=g.scalar("Ember", 1.0), Time=g.node(unreal.MaterialExpressionTime)), P.MP_EMISSIVE_COLOR)
    return g.finish()


def beam():
    """The lighthouse beam as a real cone of lit air.

    The mesh only says which pixels to shade. For each one the view ray is cut against the cone
    and the scenery, and the mist along what is left is added up.
    """
    g = sprite("M_Beam", blend_mode=unreal.BlendMode.BLEND_ADDITIVE, disable_depth_test=True)
    code = """
struct FMist {
    float h(float3 p) { return frac(sin(dot(p, float3(127.1, 311.7, 74.7))) * 43758.5453); }
    float n(float3 p) {
        float3 i = floor(p), f = frac(p);
        f = f * f * (3 - 2 * f);
        return lerp(lerp(lerp(h(i), h(i + float3(1, 0, 0)), f.x), lerp(h(i + float3(0, 1, 0)), h(i + float3(1, 1, 0)), f.x), f.y),
                    lerp(lerp(h(i + float3(0, 0, 1)), h(i + float3(1, 0, 1)), f.x), lerp(h(i + float3(0, 1, 1)), h(i + float3(1, 1, 1)), f.x), f.y), f.z);
    }
} Mist;
if (Side > 0) return 0;
float3 Axis = normalize(Direction.rgb);
float3 D = normalize(P - Camera);
float3 O = Camera - Origin.rgb;
float Ax = dot(O, Axis), Bx = dot(D, Axis);
float3 Op = O - Axis * Ax, Dp = D - Axis * Bx;
float R = Radius + Spread * Ax;
float A = dot(Dp, Dp) - Spread * Spread * Bx * Bx;
float B = 2 * (dot(Op, Dp) - Spread * Bx * R);
float C = dot(Op, Op) - R * R;
float Behind = SceneDepth / max(dot(D, View.ViewForward), 0.05);
float Lo = 0, Hi = Behind;
if (abs(Bx) > 1e-5) {
    float T1 = -Ax / Bx, T2 = (Length - Ax) / Bx;
    Lo = max(Lo, min(T1, T2));
    Hi = min(Hi, max(T1, T2));
} else if (Ax < 0 || Ax > Length) {
    return 0;
}
float Disc = B * B - 4 * A * C;
if (abs(A) > 1e-6 && Disc > 0) {
    float Q = sqrt(Disc);
    float Near = min((-B - Q) / (2 * A), (-B + Q) / (2 * A));
    float Far = max((-B - Q) / (2 * A), (-B + Q) / (2 * A));
    if (A > 0) {
        Lo = max(Lo, Near);
        Hi = min(Hi, Far);
    } else {
        float First = min(Hi, Near) - Lo, Second = Hi - max(Lo, Far);
        if (First > Second) Hi = min(Hi, Near); else Lo = max(Lo, Far);
    }
} else if (A > 0) {
    return 0;
}
if (Hi <= Lo) return 0;
const int Steps = 24;
float Step = (Hi - Lo) / Steps;
float Jitter = frac(52.9829189 * frac(dot(Parameters.SvPosition.xy + View.StateFrameIndexMod8 * 5.588, float2(0.06711056, 0.00583715))));
float Sum = 0;
for (int i = 0; i < Steps; i++) {
    float3 X = O + D * (Lo + (i + Jitter) * Step);
    float S = dot(X, Axis);
    float Wide = Radius + Spread * S;
    float Q = length(X - Axis * S) / Wide;
    float Soft = exp(-Q * Q * 3.0) * saturate(1 - Q * Q);
    // The far end thins out over most of the length, so the beam never stops short.
    float Tail = saturate((Length - S) / (Length * 0.75));
    float Along = saturate(S / 200.0) / (1 + S / Falloff) * Tail * Tail;
    float3 W = (X + Origin.rgb) * 0.004 + float3(Time * 0.45, Time * 0.13, Time * 0.22);
    float Thick = 0.45 + Mist.n(W) * 0.75 + Mist.n(W * 3.1) * 0.35;
    Sum += Soft * Along * Thick * Step / (Wide + 120.0);
}
// Haze throws light onward, so a beam turned toward you blazes.
float Toward = saturate(dot(-D, Axis));
return Colour.rgb * Sum * Bright * (0.75 + 3.5 * pow(Toward, 8.0));
"""
    g.to(g.custom(code, 3, P=g.world_position(), Camera=g.node(unreal.MaterialExpressionCameraPositionWS),
                  SceneDepth=g.node(unreal.MaterialExpressionSceneDepth), Time=g.node(unreal.MaterialExpressionTime),
                  Origin=data_colour(g, "Origin", 4, (0.0, 0.0, 0.0)),
                  Direction=data_colour(g, "Direction", 8, (1.0, 0.0, 0.0)),
                  Radius=g.scalar("Radius", 55.0), Spread=g.scalar("Spread", 0.06), Length=g.scalar("Length", 14000.0),
                  Falloff=g.scalar("Falloff", 2600.0), Colour=g.vector("Tint", (1.0, 0.88, 0.62)),
                  Bright=data(g, "Brightness", 2, 1.0), Side=g.node(unreal.MaterialExpressionTwoSidedSign)),
         P.MP_EMISSIVE_COLOR)
    return g.finish()


def sky():
    """The atmosphere's own sky with the night's stars and moon laid into it. Clouds pass in front."""
    g = Graph(FOLDER, "M_Sky", shading_model=UNLIT, two_sided=True, is_sky=True)
    g.to(g.custom("""
struct FStars {
    float h(float3 p) { return frac(sin(dot(p, float3(127.1, 311.7, 74.7))) * 43758.5453); }
    float n(float3 p) {
        float3 i = floor(p), f = frac(p);
        f = f * f * (3 - 2 * f);
        return lerp(lerp(lerp(h(i), h(i + float3(1, 0, 0)), f.x), lerp(h(i + float3(0, 1, 0)), h(i + float3(1, 1, 0)), f.x), f.y),
                    lerp(lerp(h(i + float3(0, 0, 1)), h(i + float3(1, 0, 1)), f.x), lerp(h(i + float3(0, 1, 1)), h(i + float3(1, 1, 1)), f.x), f.y), f.z);
    }
} S;
float3 D = normalize(P - Camera);
float3 Colour = Atmosphere + Disk;
if (Night <= 0.001 || D.z < -0.02) return Colour;

// Stars: at most one in each small cell, mostly faint.
float3 Stars = 0;
for (int Layer = 0; Layer < 2; Layer++) {
    float3 G = D * (Layer == 0 ? 130.0 : 310.0);
    float3 Cell = floor(G);
    float Pick = S.h(Cell + Layer * 7.0);
    float Rare = Layer == 0 ? 0.975 : 0.955;
    if (Pick > Rare) {
        float3 At = float3(S.h(Cell + 1.1), S.h(Cell + 2.2), S.h(Cell + 3.3)) * 0.6 + 0.2;
        float Dist = length(G - Cell - At);
        float Bright = pow((Pick - Rare) / (1 - Rare), 4.0);
        float Twinkle = 0.75 + 0.25 * sin(Time * (2.0 + Pick * 5.0) + Pick * 600.0);
        float3 Hue = lerp(float3(0.7, 0.8, 1.0), float3(1.0, 0.9, 0.75), S.h(Cell + 5.0));
        Stars += Hue * saturate(1 - Dist * Dist * 9.0) * (0.04 + Bright) * Twinkle * (Layer == 0 ? 0.55 : 0.22);
    }
}
// A faint river of them across the sky.
float3 Pole = normalize(float3(0.55, 0.35, 0.75));
float Band = exp(-pow(dot(D, Pole) * 4.5, 2.0));
float Cloudy = S.n(D * 9.0) * 0.6 + S.n(D * 23.0) * 0.4;
Stars += float3(0.012, 0.015, 0.024) * Band * saturate(Cloudy * 1.8 - 0.45);

// The moon, larger than life, with its seas and a halo in the damp air.
float3 M = normalize(MoonAt.rgb);
float C = dot(D, M);
float3 Moon = float3(0.35, 0.45, 0.7) * (pow(saturate(C), 900.0) * 0.12 + pow(saturate(C), 60.0) * 0.012);
if (C > 0.999) {
    float3 Side = normalize(cross(float3(0, 0, 1), M));
    float3 Top = cross(M, Side);
    float2 Q = float2(dot(D, Side), dot(D, Top)) / 0.0175;
    float R = length(Q);
    float Face = smoothstep(1.0, 0.94, R);
    float Seas = S.n(float3(Q * 2.2, 1.0)) * 0.55 + S.n(float3(Q * 5.0, 3.0)) * 0.3 + S.n(float3(Q * 13.0, 5.0)) * 0.15;
    float Round = sqrt(saturate(1 - R * R * 0.75));
    // Dim enough that the dark seas on it survive the bloom.
    Moon += float3(0.78, 0.84, 0.95) * Face * (0.4 + 0.6 * Round) * (1.2 - saturate(Seas * 2.6 - 0.8) * 0.85) * 0.7;
    Stars *= 1 - Face;
}
float Clear = saturate(D.z * 5.0 + 0.1);
return Colour + (Stars * saturate(1 - Storm * 1.6) + Moon * saturate(1 - Storm * 0.8)) * Night * Clear;
""", 3, P=g.world_position(), Camera=g.node(unreal.MaterialExpressionCameraPositionWS),
                  Atmosphere=g.node(unreal.MaterialExpressionSkyAtmosphereViewLuminance),
                  Disk=g.node(unreal.MaterialExpressionSkyAtmosphereLightDiskLuminance, light_index=0),
                  Time=g.node(unreal.MaterialExpressionTime), Night=g.scalar("Night", 1.0),
                  Storm=g.scalar("Storm", 0.0), MoonAt=g.vector("MoonDirection", (0.63, -0.53, 0.57))),
         P.MP_EMISSIVE_COLOR)
    return g.finish()


def main():
    if library.does_directory_exist(FOLDER) and library.list_assets(FOLDER):
        raise RuntimeError("Effects are still there; run Tools/rebuild_art.ps1")
    burst(texture("Explosion"))
    block = noise_block()
    flame(block, texture("Fire"))
    blaze(block)
    plume(block)
    smoke(block)
    spark()
    glow()
    scorch()
    beam()
    sky()
    unreal.log("KEEPER_EFFECTS_BUILT")


main()
