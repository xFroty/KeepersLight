"""Imports the fire and smoke flipbooks and builds the effect materials.

Run it through Tools/rebuild_art.ps1 (-Only effects rebuilds just these). Everything lands in
/Game/KeepersLight/Art/Effects, which the script expects to find empty.

The sprites are driven per particle through custom primitive data, so the game needs no dynamic
material instances for them:
    0 frame   1 fade   2 brightness   3 phase   4-7 colour   8-11 second colour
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


def fire(atlas):
    """A looping flame. Phase staggers neighbours; Colour with alpha above zero recolours it (flares)."""
    g = sprite("M_Fire", blend_mode=unreal.BlendMode.BLEND_ALPHA_COMPOSITE)
    sample = g.custom("""
float F = frac(Time * 30.0 / 64.0 + Phase) * 64.0;
float F0 = floor(F), F1 = fmod(F0 + 1, 64.0);
float2 U0 = (UV + float2(fmod(F0, 8.0), floor(F0 / 8.0))) / 8.0;
float2 U1 = (UV + float2(fmod(F1, 8.0), floor(F1 / 8.0))) / 8.0;
return lerp(Texture2DSample(Atlas, AtlasSampler, U0), Texture2DSample(Atlas, AtlasSampler, U1), F - F0);
""", 4, UV=g.node(unreal.MaterialExpressionTextureCoordinate), Time=g.node(unreal.MaterialExpressionTime),
                      Phase=data(g, "Phase", 3, 0.0),
                      Atlas=g.node(unreal.MaterialExpressionTextureObjectParameter, parameter_name="Atlas",
                                   texture=atlas, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR))
    soft = softness(g, 25.0, 60.0)
    fade = data(g, "Fade", 1, 1.0)
    colour = data_colour(g, "Colour", 4, (0.0, 0.0, 0.0))
    recolour = data(g, "Recolour", 0, 0.0)
    g.to(g.custom(RAMP + """
float H = saturate(S.r * S.r * 1.1);
float3 Dyed = Colour.rgb * H * 3.5 + H * H * H * 2.5;
float3 Flame = lerp(Ramp.c(H), Dyed, Recolour) * Bright;
float3 Smoke = float3(0.012, 0.01, 0.01) * (S.g + S.a * 0.3);
return (Flame + Smoke) * Fade * Soft;
""", 3, S=sample, Colour=colour, Recolour=recolour, Bright=data(g, "Brightness", 2, 1.0), Fade=fade, Soft=soft),
         P.MP_EMISSIVE_COLOR)
    # Flames barely hide what is behind them.
    g.to(g.custom("return saturate(S.a * Fade * Soft * 0.55);", 1, S=sample, Fade=fade, Soft=soft), P.MP_OPACITY)
    return g.finish()


def smoke(atlas):
    """One of four billows. Colour is the light on it, Second the glow of a fire underneath."""
    g = sprite("M_Smoke", blend_mode=unreal.BlendMode.BLEND_ALPHA_COMPOSITE)
    sample = g.custom("""
float V = floor(Variant + 0.5);
float2 U = (UV + float2(fmod(V, 2.0), floor(V / 2.0))) / 2.0;
return Texture2DSample(Atlas, AtlasSampler, U);
""", 4, UV=g.node(unreal.MaterialExpressionTextureCoordinate), Variant=data(g, "Frame", 0, 0.0),
                      Atlas=g.node(unreal.MaterialExpressionTextureObjectParameter, parameter_name="Atlas",
                                   texture=atlas, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR))
    soft = softness(g, 110.0, 200.0)
    fade = data(g, "Fade", 1, 1.0)
    g.to(g.custom("""
float3 Lit = Colour.rgb * (S.g * 1.6 + S.a * 0.3);
float3 Glow = Under.rgb * S.a * (1 - S.g * 0.5) * saturate(UV.y * 1.4);
return (Lit + Glow) * Fade * Soft;
""", 3, S=sample, UV=g.node(unreal.MaterialExpressionTextureCoordinate),
                  Colour=data_colour(g, "Colour", 4, (0.05, 0.05, 0.055)),
                  Under=data_colour(g, "Second", 8, (0.0, 0.0, 0.0)), Fade=fade, Soft=soft), P.MP_EMISSIVE_COLOR)
    g.to(g.custom("return saturate(S.a * Fade * Soft);", 1, S=sample, Fade=fade, Soft=soft), P.MP_OPACITY)
    return g.finish()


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
    atlases = {name: texture(name) for name in ("Explosion", "Fire", "Puffs")}
    burst(atlases["Explosion"])
    fire(atlases["Fire"])
    smoke(atlases["Puffs"])
    spark()
    glow()
    scorch()
    beam()
    sky()
    unreal.log("KEEPER_EFFECTS_BUILT")


main()
