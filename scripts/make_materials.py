"""Builds the Phase 2 materials in /Game/Materials from code, so they can be regenerated and reviewed.

- M_Water: water surface. Vertex shader displaces by the same 48-wave sum the physics uses (FWaveField), plus on
  the open sea the FFT ocean's two cascades (FOcean, uploaded as float textures each frame, masked where the sea
  reaches);
  pixel shader adds per-pixel wave normals, wind ripples from the cat's-paw map (the wind field's surface
  roughness), rain ripples, whitecaps and wake foam.
- M_Rain: translucent falling streaks for cylinders around the camera (Rain v2: one instance per layer).
- M_RainDrops: Rain v2's box of drops round the camera (High and Ultra), placed by WPO.
- M_RainCurtain (W5b): a storm's rain curtains and rain foot seen from afar, instanced cards facing the camera.
- M_Emissive: unlit glow (lightning).
- M_Sail: two-sided lit cloth.
- M_BoatSurface, M_BoatMast and the MI_Boat_* library (Visual V2): gelcoat with clear coat, antifouling, non-skid,
  metals, plastic and varnished wood; wet below the splash line and on deck in rain and spray (MPC_Boat).
Run with scripts/make-content.sh.
"""
import os
import sys
import unreal

# Waves at the shore (docs/shore-wash/): the HLSL M_WaterV4 shares with the banks' materials (M_Ground, M_ShoreEdge).
sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "Tools", "envloop", "shore-wash"))
import shore_wash  # noqa: E402
# Shore plants in the wind and the wet world (docs/wet-world/): the HLSL the plants, trees and land materials share.
sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "Tools", "envloop", "wet-world"))
import wet_world as W  # noqa: E402

NUM_WAVES = 48
MEL = unreal.MaterialEditingLibrary
ASSETS = unreal.AssetToolsHelpers.get_asset_tools()
FOLDER = "/Game/Materials"


def new_material(name):
    path = f"{FOLDER}/{name}"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    return ASSETS.create_asset(name, FOLDER, unreal.Material, unreal.MaterialFactoryNew())


# World streaming (docs/world-streaming): the render frame's origin follows the boat (UWorld::SetNewWorldOrigin every 20 km,
# SailingFrame.h), while every map-anchored thing a material reads (wave phases, wind and sea maps, the weather map, the
# storm front, world-aligned patterns) is in the world's map frame. So every world, camera and object position node a
# material reads is put back in the map frame: the position plus MPC_World.RenderOrigin (cm, set by the game mode). All
# of them move together, so distances and directions between them are unchanged.
MAP_FRAME_POSITIONS = ("MaterialExpressionWorldPosition", "MaterialExpressionCameraPositionWS", "MaterialExpressionObjectPositionWS")


def node(mat, cls, x, y, **props):
    n = MEL.create_material_expression(mat, cls, x, y)
    for k, v in props.items():
        n.set_editor_property(k, v)
    if cls.__name__ in MAP_FRAME_POSITIONS:
        origin = MEL.create_material_expression(mat, unreal.MaterialExpressionCollectionParameter, x - 220, y + 40)
        origin.set_editor_property("collection", world_collection())
        origin.set_editor_property("parameter_name", "RenderOrigin")
        mask = MEL.create_material_expression(mat, unreal.MaterialExpressionComponentMask, x - 120, y + 40)
        for c, on in (("r", True), ("g", True), ("b", True), ("a", False)):
            mask.set_editor_property(c, on)
        MEL.connect_material_expressions(origin, "", mask, "")
        add = MEL.create_material_expression(mat, unreal.MaterialExpressionAdd, x + 120, y)
        MEL.connect_material_expressions(n, "", add, "A")
        MEL.connect_material_expressions(mask, "", add, "B")
        return add
    return n


def scalar(mat, name, default, x, y):
    return node(mat, unreal.MaterialExpressionScalarParameter, x, y, parameter_name=name, default_value=default)


def vector(mat, name, default, x, y):
    return node(mat, unreal.MaterialExpressionVectorParameter, x, y, parameter_name=name, default_value=unreal.LinearColor(*default))


def custom(mat, code, inputs, output_type, x, y, extra_outputs=()):
    c = node(mat, unreal.MaterialExpressionCustom, x, y)
    c.set_editor_property("code", code)
    c.set_editor_property("output_type", output_type)
    def make_input(name):
        i = unreal.CustomInput()
        i.set_editor_property("input_name", name)
        return i

    def make_output(name, kind):
        o = unreal.CustomOutput()
        o.set_editor_property("output_name", name)
        o.set_editor_property("output_type", kind)
        return o

    c.set_editor_property("inputs", [make_input(n) for n in inputs])
    if extra_outputs:
        c.set_editor_property("additional_outputs", [make_output(n, t) for n, t in extra_outputs])
    return c


def linear_default():
    """A tiny black texture without sRGB: the default for the float-data texture parameters (linear samplers)."""
    path = f"{FOLDER}/T_LinearBlack"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        return unreal.load_asset(path)
    import os, struct, tempfile, zlib
    raw = b"".join(b"\x00" + b"\x00\x00\x00" * 4 for _ in range(4))
    def chunk(t, d):
        return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 4, 4, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b"")
    file = os.path.join(tempfile.gettempdir(), "T_LinearBlack.png")
    open(file, "wb").write(png)
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", file)
    task.set_editor_property("destination_path", FOLDER)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", False)
    ASSETS.import_asset_tasks([task])
    tex = unreal.load_asset(path)
    tex.set_editor_property("srgb", False)
    tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_VECTOR_DISPLACEMENTMAP)
    unreal.EditorAssetLibrary.save_loaded_asset(tex)
    return tex


def connect(a, a_out, b, b_in):
    # A tuple of targets: the same input on each (M_WaterV4's twin custom nodes); a dict of sources: the output's static
    # switch (M_WaterV4's shade outputs, by pin name).
    if isinstance(b, tuple):
        for t in b:
            connect(a, a_out, t, b_in)
        return
    if isinstance(a, dict):
        a, a_out = a[a_out], ""
    if not MEL.connect_material_expressions(a, a_out, b, b_in):
        raise RuntimeError(f"connect failed: {a.get_name()}.{a_out} -> {b.get_name()}.{b_in}")


CURVATURE_CODE = """
// Visual V6: the earth's curvature as the eye sees it over water: everything drops d^2 / 2R below the camera's tangent
// plane, with R the earth's radius stretched by standard refraction (7/6 of 6371 km). 8 m at 10 km, 31 m at 20 km: far
// shores sink behind the horizon and a tower's foot is lost before its top.
float2 d = (WP - Cam).xy;
return float3(0.0, 0.0, -dot(d, d) / (2.0 * 7.433e8));
"""


def curvature(mat, x, y):
    """A WPO node (cm) for the earth's curvature; add it to the material's other offsets."""
    c = custom(mat, CURVATURE_CODE, ["WP", "Cam"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, x, y)
    connect(node(mat, unreal.MaterialExpressionWorldPosition, x - 300, y), "", c, "WP")
    connect(node(mat, unreal.MaterialExpressionCameraPositionWS, x - 300, y + 80), "", c, "Cam")
    return c


def with_curvature(mat, wpo, x, y):
    """wpo + the curvature drop."""
    add = node(mat, unreal.MaterialExpressionAdd, x, y)
    connect(wpo, "", add, "A")
    connect(curvature(mat, x - 300, y + 100), "", add, "B")
    return add


# ---------------------------------------------------------------- water
# W3, sea state by direction (SeaState.h, docs/water-3): how much of each wave train there is at a point. The atlas
# (AWaterSurface::UploadSeaMap) is seven tiles side by side, each Cols x Rows texels of RGBA half floats: tile t's channel
# c scales component 4t + c (the long waves, as the WaveAmp vectors pack them), tile 6's R the short waves (the rest of
# the components and the FFT detail). SeaRect: origin north, east (m), cell (m), rows; SeaP: cols, atlas width, height,
# 1 when bound (else every ratio is 1). The index is clamped inside a tile, as FSeaMap::Sample clamps at the edge, so
# the bilinear filter never reads the next tile. Mirrors FSeaMap::Sample.
SEA_ATLAS = """
float2 seaI = clamp(float2((p.x - SeaRect.x) / SeaRect.z, (p.y - SeaRect.y) / SeaRect.z), 0.0, float2(SeaRect.w - 1.0, SeaP.x - 1.0));
float2 seaUV = float2(seaI.y + 0.5, seaI.x + 0.5) / SeaP.yz;
float seaTile = SeaP.x / SeaP.y;
float4 S0 = lerp(1.0, Sea.SampleLevel(SeaSampler, seaUV, 0), SeaP.w);
float4 S1 = lerp(1.0, Sea.SampleLevel(SeaSampler, seaUV + float2(seaTile, 0.0), 0), SeaP.w);
float4 S2 = lerp(1.0, Sea.SampleLevel(SeaSampler, seaUV + float2(2.0 * seaTile, 0.0), 0), SeaP.w);
float4 S3 = lerp(1.0, Sea.SampleLevel(SeaSampler, seaUV + float2(3.0 * seaTile, 0.0), 0), SeaP.w);
float4 S4 = lerp(1.0, Sea.SampleLevel(SeaSampler, seaUV + float2(4.0 * seaTile, 0.0), 0), SeaP.w);
float4 S5 = lerp(1.0, Sea.SampleLevel(SeaSampler, seaUV + float2(5.0 * seaTile, 0.0), 0), SeaP.w);
float SShort = lerp(1.0, Sea.SampleLevel(SeaSampler, seaUV + float2(6.0 * seaTile, 0.0), 0).r, SeaP.w);
"""

# The short scale alone (the pixels' FFT detail).
SEA_SHORT = """
float2 seaI = clamp(float2((p.x - SeaRect.x) / SeaRect.z, (p.y - SeaRect.y) / SeaRect.z), 0.0, float2(SeaRect.w - 1.0, SeaP.x - 1.0));
float3 seaShortBank = Sea.SampleLevel(SeaSampler, float2(seaI.y + 0.5 + 6.0 * SeaP.x, seaI.x + 0.5) / SeaP.yz, 0).rgb;
float SShort = lerp(1.0, seaShortBank.r, SeaP.w);
"""


def sea_amps(n):
    """The amplitude vectors scaled by the sea map: A<i>s."""
    return "\n".join(f"float4 A{i}s = A{i} * " + (f"S{i}" if i < 6 else "SShort") + ";" for i in range(n // 4))


def sea_params(mat, x, y):
    """The sea atlas and its rectangles (unbound: SeaP.w = 0, every ratio 1)."""
    linear = linear_default()
    t = node(mat, unreal.MaterialExpressionTextureObjectParameter, x, y, parameter_name="SeaMap", texture=linear,
             sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    return t, vector(mat, "SeaRect", (0, 0, 50, 1), x, y + 150), vector(mat, "SeaParams", (1, 7, 1, 0), x, y + 250)


def connect_sea(sea, c):
    connect(sea[0], "", c, "Sea")
    connect(sea[1], "RGBA", c, "SeaRect")
    connect(sea[2], "RGBA", c, "SeaP")


def wave_terms(kind):
    lines = []
    for i in range(NUM_WAVES):
        amp = f"A{i // 4}s.{'xyzw'[i % 4]}"
        arg = f"W{i}.x * p.x + W{i}.y * p.y - W{i}.z * T + W{i}.w"
        # Components with no energy in the current sea are skipped (a uniform branch: cheap on the GPU).
        if kind == "height":
            lines.append(f"[branch] if ({amp} > 1e-5) h += {amp} * sin({arg});")
        else:
            lines.append(f"[branch] if ({amp} > 1e-5) {{ float s, c; sincos({arg}, s, c); float a = {amp} * fade; h += a * s; sx += a * W{i}.x * c; sy += a * W{i}.y * c; }}")
    return "\n".join(lines)



# docs/big-seas/: the open sea's long waves on FOceanSeas' ladder (sailing.BigSeas). AWaterSurface then binds OceanA to an
# atlas instead of the 480 m tile (OceanP.z = 2): cascades 1 to 12 of the ladder in a 4 x 3 grid of 66^2 blocks (the 64^2
# grid with a one-texel wrap gutter all round, so the hardware's bilinear read stays inside its block) and one last row
# of 12 texels, each cascade's (cos / cell, sin / cell, 1 = running, 0). Texel RGBA = height, slope x, slope y (map frame).
# OceanB (cascade 0, the 60 m tile) is read as before. Keep it line for line with FOceanSeas::AtlasRead (OceanSeas.cpp).
# Read through OceanA's own sampler: no new texture or sampler slot.
BIG_SEAS_HLSL = """
float bh = 0.0, bsx = 0.0, bsy = 0.0;
[branch] if (OceanP.z > 1.5)
{
    [loop] for (int bc = 0; bc < 12; bc++)
    {
        float4 bq = OceanA.SampleLevel(OceanASampler, float2((bc + 0.5) / 264.0, 198.5 / 199.0), 0);
        [branch] if (bq.z > 0.5)
        {
            float2 bu = float2(bq.x * p.x + bq.y * p.y, -bq.y * p.x + bq.x * p.y);   // cells along the cascade's axes
            float2 bf = frac(bu / 64.0) * 64.0;
            float2 bo = float2(fmod((float)bc, 4.0), floor(bc / 4.0)) * 66.0 + 1.5;
            float4 bv = OceanA.SampleLevel(OceanASampler, (float2(bf.y, bf.x) + bo) / float2(264.0, 199.0), 0);
            bh += bv.r; bsx += bv.g; bsy += bv.b;
        }
    }
}
"""

WPO_CODE = """
float3 p = P * 0.01;
float3 cam = Cam * 0.01;
float fade = saturate(1.0 - distance(p.xy, cam.xy) / Fade);
float h = 0.0;
""" + SEA_ATLAS + sea_amps(NUM_WAVES) + wave_terms("height") + """
float ho = 0.0;
float om = 0.0;
[branch] if (OceanP.z > 0.0)
{
    float2 mr = (p.xy - OceanMaskRect.xy) / OceanMaskRect.zw;
    om = (all(mr >= 0.0) && all(mr <= 1.0)) ? OceanMask.SampleLevel(OceanMaskSampler, float2(mr.y, mr.x), 0).r : 1.0;
}
// W2 (the gulf-swell handoff): the FFT ocean only where the mask lets the open sea in (in the bay it cost 0.1 to
// 0.17 ms for nothing). Two cascades (texel i,j = the grid point at x = i * cell north, y = j * cell east), faded far out.
[branch] if (om > 0.001)
{
    float of = om * saturate(1.0 - distance(p.xy, cam.xy) / OceanP.w);
    float4 oa = OceanP.z > 1.5 ? 0.0 : OceanA.SampleLevel(OceanASampler, float2(p.y, p.x) / OceanP.x + 0.5 / 64.0, 0);
    float4 ob = OceanB.SampleLevel(OceanBSampler, float2(p.y, p.x) / OceanP.y + 0.5 / 64.0, 0);
""" + BIG_SEAS_HLSL + """
    ho = (oa.r + ob.r + bh) * of;
}
return float3(0.0, 0.0, (h * fade + ho) * 100.0);
"""

SHADE_CODE = """
float3 p = P * 0.01;
float3 cam = Cam * 0.01;
float dist = distance(p.xy, cam.xy);
float fade = saturate(1.0 - dist / Fade);
float h = 0.0, sx = 0.0, sy = 0.0;
""" + SEA_ATLAS + sea_amps(NUM_WAVES) + """
[branch] if (fade > 0.0)
{
""" + wave_terms("normal") + """
}
float ho = 0.0;
float om = 0.0;
[branch] if (OceanP.z > 0.0)
{
    float2 mr = (p.xy - OceanMaskRect.xy) / OceanMaskRect.zw;
    om = (all(mr >= 0.0) && all(mr <= 1.0)) ? OceanMask.SampleLevel(OceanMaskSampler, float2(mr.y, mr.x), 0).r : 1.0;
}
// W2 (the gulf-swell handoff): the FFT ocean only where the mask lets the open sea in (in the bay it cost 0.1 to
// 0.17 ms for nothing). Two cascades (texel i,j = the grid point at x = i * cell north, y = j * cell east), faded far out.
[branch] if (om > 0.001)
{
    float of = om * saturate(1.0 - distance(p.xy, cam.xy) / OceanP.w);
    float4 oa = OceanP.z > 1.5 ? 0.0 : OceanA.SampleLevel(OceanASampler, float2(p.y, p.x) / OceanP.x + 0.5 / 64.0, 0);
    float4 ob = OceanB.SampleLevel(OceanBSampler, float2(p.y, p.x) / OceanP.y + 0.5 / 64.0, 0);
""" + BIG_SEAS_HLSL + """
    ho = (oa.r + ob.r + bh) * of;
    sx += (oa.g + ob.g + bsx) * of;
    sy += (oa.b + ob.b + bsy) * of;
    h += ho;
}
// Cat's paws: local wind relative to 15 kn, from the same wind field the sails feel (CPU-filled map).
// W2: the two-level wind map (AWaterSurface: near 3.2 km round the boat, far 16 km; both wrap-around, sampled at the
// world position over their size). Each fades into the coarser one towards its edge, the far one into the sea's mean
// wind (WindP) beyond. R: the roughness the water shows (x 2.5 = local wind / 8 m/s); G, B: the local downwind direction;
// A: the slow wind (x 20 m/s), for slicks and windrows.
// docs/lake-streaks/: each map is refreshed a strip at a time, a whole pass every 0.8 s (1.6 s on Ultra); drawn as it
// was written, puffs, lulls and the ripples' direction moved in ticks. AWaterSurface now keeps the last two whole passes
// and WindBlend (x near, y far) slides from the older to the newer on the render clock. Both read through their map's
// own sampler (no extra sampler slots).
float4 wNear = lerp(GustPrev.SampleLevel(GustSampler, p.xy / GustRect.z, 0), Gust.SampleLevel(GustSampler, p.xy / GustRect.z, 0), WindBlend.x);
float4 wFar = lerp(WindFarPrev.SampleLevel(WindFarSampler, p.xy / WindFarRect.z, 0), WindFar.SampleLevel(WindFarSampler, p.xy / WindFarRect.z, 0), WindBlend.y);
float2 eN = abs(p.xy - GustRect.xy) / (0.5 * GustRect.z);
float2 eF = abs(p.xy - WindFarRect.xy) / (0.5 * WindFarRect.z);
float4 wMean = float4(WindP.z / 20.0, 0.5 + 0.5 * WindP.x, 0.5 + 0.5 * WindP.y, WindP.z / 20.0);
float4 wMap = lerp(lerp(wMean, wFar, 1.0 - smoothstep(0.75, 0.95, max(eF.x, eF.y))), wNear, 1.0 - smoothstep(0.72, 0.92, max(eN.x, eN.y)));
float rough = wMap.r * 2.5;
float2 ldir = normalize(wMap.gb * 2.0 - 1.0 + float2(1e-4, 0.0));
float slowMs = wMap.a * 20.0;
float2 guv = p.xy / GustRect.z;
float near = saturate(1.0 - dist / 1500.0);
// Wind ripples: short capillary-gravity waves along the wind, stronger where it blows harder. Along the sea's mean wind
// (sailing-feedback #30): u and v are metres from the map's origin, so a local direction that varies across the wind map's
// texels multiplied its change by that distance into moire.
float2 d = normalize(WindP.xy + float2(1e-4, 0.0));
float2 n = float2(-d.y, d.x);
float u = dot(p.xy, d), v = dot(p.xy, n);
float rip = saturate(rough - 0.12) * 0.075 * near;
float rx = 0.0, ry = 0.0;
{ float k = 9.0;  float c = cos(k * u + 2.0 * v - T * 9.4 + 1.3);  rx += k * c; ry += 2.0 * c; }
{ float k = 14.0; float c = cos(k * u - 5.0 * v - T * 11.7 + 4.1); rx += k * c * 0.6; ry -= 5.0 * c * 0.6; }
{ float k = 6.0;  float c = cos(k * u + 7.5 * v - T * 7.7 + 2.2);  rx += k * c * 0.8; ry += 7.5 * c * 0.8; }
{ float k = 21.0; float c = cos(k * u + 9.0 * v - T * 14.3 + 0.7); rx += k * c * 0.35; ry += 9.0 * c * 0.35; }
float2 rs = (d * rx + n * ry) * rip * 0.1;
sx += rs.x; sy += rs.y;
// Rain: a fine, busy roughness on the surface.
float rr = Rain * 0.06 * near;
sx += rr * (sin(p.x * 61.0 + T * 23.0) * cos(p.y * 47.0 - T * 17.0) + sin(p.y * 83.0 + T * 31.0));
sy += rr * (cos(p.x * 53.0 - T * 29.0) * sin(p.y * 71.0 + T * 19.0) + cos(p.x * 97.0 - T * 27.0));
// Whitecaps on the crests, by the Beaufort scale: the first scattered ones at 7-10 kn (Force 3), numerous at 11-16,
// many at 17-21, everywhere from 22. They follow the local wind (from the cat's-paw map), so a gust front shows as a
// band of breaking crests and a puff shows as a patch of them.
float slope = length(float2(sx, sy));
float localKnots = rough * 15.56;
float capsLevel = saturate((localKnots - 7.0) / 15.0);
// Wind sets how much of the water is breaking (about 1% at Force 3, 5% at Force 4, 20% at Force 6); each cap is
// bright white. Caps are short along the wind and long across it, drift downwind, and sit on the crests.
float cover = 0.2 * pow(capsLevel, 1.5) * WindP.w; // W0: the water body's share of the sea's caps (fresh water 0.4)
float2 q = float2(dot(p.xy, d), dot(p.xy, n));
float n1 = 0.5 + 0.5 * sin(q.x * 1.3 - T * 1.6 + sin(q.y * 0.5) * 2.0);
float n2 = 0.5 + 0.5 * sin(q.y * 0.45 + sin(q.x * 0.7 + T * 0.4) * 2.0);
float n3 = 0.5 + 0.5 * sin(p.x * 0.23 + p.y * 0.31 + T * 0.2 + sin(p.y * 0.17) * 1.5);
float blob = n1 * lerp(0.55, 1.0, n2) * lerp(0.6, 1.0, n3);
float thr = 1.0 - 2.2 * cover;
float sharp = smoothstep(thr, thr + 0.06, blob) * (cover > 0.0 ? 1.0 : 0.0) * lerp(0.6, saturate(h * 6.0 + 0.6), fade)
    * (1.0 + 0.5 * saturate((slope - 0.12) * 5.0));
// Far off the caps are smaller than a pixel: show their average whiteness instead of shimmering flecks.
float caps = lerp(saturate(sharp) * 0.9, cover * 0.9, saturate((dist - 250.0) / 1200.0));
// Wake and bow wave foam from the boat (CPU-filled map around the boat).
float2 wuv = (p.xy - WakeRect.xy) / WakeRect.z + 0.5;
float inside = step(0.0, wuv.x) * step(wuv.x, 1.0) * step(0.0, wuv.y) * step(wuv.y, 1.0);
float wake = Wake.SampleLevel(WakeSampler, saturate(wuv), 0).r * inside;
// Break the foam into streaks and patches rather than a smooth white band.
float breakup = saturate(0.35 + 0.65 * (0.5 + 0.5 * sin(p.x * 3.1 + sin(p.y * 2.3) * 2.0)) * (0.5 + 0.5 * sin(p.y * 2.7 + sin(p.x * 1.9 + T * 0.3) * 2.0)));
wake *= breakup;
Foam = saturate(caps + wake);
OceanShare = om;
// Debug view (DebugGust > 0): show the cat's-paw map as foam.
Foam = DebugGust > 1.5 ? frac(guv.x * 8.0) * step(0.5, frac(guv.y * 8.0)) : lerp(Foam, saturate(rough / 2.5), saturate(DebugGust));
// Sailors read puffs relative to the wind around them: compare local wind with the lake's mean wind (W0: not the wind at
// the boat, which turned the whole lake into a lull whenever she sat in a puff).
float gustRatio = (rough * 8.0) / max(WindP.z, 1.0);
Dark = saturate((gustRatio - 0.95) * 2.5);
// Ruffled water reflects less of the bright sky: cat's paws read as dark patches, the gust front as a dark line.
Rough = lerp(0.02, 0.3, saturate((rough - 0.4) * 0.8)) + 0.08 * saturate((gustRatio - 1.0) * 3.0) + Rain * 0.08;
return normalize(float3(-sx, -sy, 1.0));
"""


def build_water():
    mat = new_material("M_Water")
    mat.set_editor_property("tangent_space_normal", False)
    pos = node(mat, unreal.MaterialExpressionWorldPosition, -1600, 0,
               world_position_shader_offset=unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
    cam = node(mat, unreal.MaterialExpressionCameraPositionWS, -1600, 100)
    time = scalar(mat, "WaveTime", 0.0, -1600, 200)
    fade = scalar(mat, "WaveFadeMeters", 900.0, -1600, 300)
    waves = [vector(mat, f"Wave{i:02d}", (0, 0, 0, 0), -1400, -2000 + i * 60) for i in range(NUM_WAVES)]
    amps = [vector(mat, f"WaveAmp{i:02d}", (0, 0, 0, 0), -1200, -2000 + i * 60) for i in range(NUM_WAVES // 4)]

    common = ["P", "Cam", "T", "Fade"] + [f"W{i}" for i in range(NUM_WAVES)] + [f"A{i}" for i in range(NUM_WAVES // 4)] \
        + ["OceanA", "OceanB", "OceanMask", "OceanP", "OceanMaskRect", "Sea", "SeaRect", "SeaP"]
    linear = linear_default()
    ocean_a = node(mat, unreal.MaterialExpressionTextureObjectParameter, -1600, 1300, parameter_name="OceanA", texture=linear,
                   sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    ocean_b = node(mat, unreal.MaterialExpressionTextureObjectParameter, -1600, 1450, parameter_name="OceanB", texture=linear,
                   sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    ocean_mask = node(mat, unreal.MaterialExpressionTextureObjectParameter, -1600, 1600, parameter_name="OceanMask", texture=linear,
                      sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    # x, y: tile sizes of the two cascades (m); z: 1 on the open sea, 0 elsewhere; w: fade distance (m).
    ocean_p = vector(mat, "OceanParams", (480, 60, 0, 6000), -1600, 1750)
    ocean_rect = vector(mat, "OceanMaskRect", (0, 0, 1, 1), -1600, 1850)
    sea = sea_params(mat, -1600, 2200)
    wpo = custom(mat, WPO_CODE, common, unreal.CustomMaterialOutputType.CMOT_FLOAT3, -600, -400)

    white = unreal.load_asset("/Engine/EngineResources/WhiteSquareTexture")
    gust_tex = node(mat, unreal.MaterialExpressionTextureObjectParameter, -1600, 500, parameter_name="GustMap", texture=white)
    wake_tex = node(mat, unreal.MaterialExpressionTextureObjectParameter, -1600, 650, parameter_name="WakeMap", texture=white)
    gust_rect = vector(mat, "GustRect", (0, 0, 3200, 1), -1600, 800)
    wake_rect = vector(mat, "WakeRect", (0, 0, 64, 0), -1600, 900)
    wind = vector(mat, "WindParams", (1, 0, 5, 0), -1600, 1000)
    rain = scalar(mat, "Rain", 0.0, -1600, 1100)
    debug = scalar(mat, "DebugGust", 0.0, -1600, 1200)
    far_tex = node(mat, unreal.MaterialExpressionTextureObjectParameter, -1600, 1950, parameter_name="WindFar", texture=white)
    far_rect = vector(mat, "WindFarRect", (0, 0, 16000, 0), -1600, 2050)
    gust_prev = node(mat, unreal.MaterialExpressionTextureObjectParameter, -1600, 2150, parameter_name="GustPrev", texture=white)
    far_prev = node(mat, unreal.MaterialExpressionTextureObjectParameter, -1600, 2250, parameter_name="WindFarPrev", texture=white)
    wind_blend = vector(mat, "WindBlend", (1, 1, 0, 0), -1600, 2350)
    shade = custom(mat, SHADE_CODE, common + ["Gust", "Wake", "GustRect", "WakeRect", "WindP", "Rain", "DebugGust", "WindFar", "WindFarRect", "GustPrev", "WindFarPrev", "WindBlend"],
                   unreal.CustomMaterialOutputType.CMOT_FLOAT3, -600, 400,
                   extra_outputs=[("Foam", unreal.CustomMaterialOutputType.CMOT_FLOAT1), ("Rough", unreal.CustomMaterialOutputType.CMOT_FLOAT1),
                                  ("Dark", unreal.CustomMaterialOutputType.CMOT_FLOAT1), ("OceanShare", unreal.CustomMaterialOutputType.CMOT_FLOAT1)])
    connect(far_tex, "", shade, "WindFar")
    connect(far_rect, "RGBA", shade, "WindFarRect")
    connect(gust_prev, "", shade, "GustPrev")
    connect(far_prev, "", shade, "WindFarPrev")
    connect(wind_blend, "RGBA", shade, "WindBlend")

    for c in (wpo, shade):
        connect(pos, "", c, "P")
        connect(cam, "", c, "Cam")
        connect(time, "", c, "T")
        connect(fade, "", c, "Fade")
        # Vector parameters carry four floats: wire their RGBA output, not the default RGB.
        for i, w in enumerate(waves):
            connect(w, "RGBA", c, f"W{i}")
        for i, a in enumerate(amps):
            connect(a, "RGBA", c, f"A{i}")
        connect(ocean_a, "", c, "OceanA")
        connect(ocean_b, "", c, "OceanB")
        connect(ocean_mask, "", c, "OceanMask")
        connect(ocean_p, "RGBA", c, "OceanP")
        connect(ocean_rect, "RGBA", c, "OceanMaskRect")
        connect_sea(sea, c)
    connect(gust_tex, "", shade, "Gust")
    connect(wake_tex, "", shade, "Wake")
    connect(gust_rect, "RGBA", shade, "GustRect")
    connect(wake_rect, "RGBA", shade, "WakeRect")
    connect(wind, "RGBA", shade, "WindP")
    connect(rain, "", shade, "Rain")
    connect(debug, "", shade, "DebugGust")

    # Turbid olive-green Texas lake water (Ray Hubbard, White Rock, Galveston Bay from above: Phase 8 RH-004, TXL-005,
    # GB-008): green and red come back from the suspended silt, blue is absorbed. Foam is white and rough.
    water_color = vector(mat, "WaterColor", (0.048, 0.054, 0.028, 1), -300, 600)
    # W2 (the gulf-swell handoff): the open sea's blue-green where the swell mask lets the sea in, the body's own colour
    # elsewhere (it tinted the whole of Galveston Bay on Low).
    ocean_color = vector(mat, "OceanColor", (0.012, 0.05, 0.06, 1), -500, 600)
    body = node(mat, unreal.MaterialExpressionLinearInterpolate, -200, 600)
    connect(water_color, "", body, "A")
    connect(ocean_color, "", body, "B")
    connect(shade, "OceanShare", body, "Alpha")
    foam_color = node(mat, unreal.MaterialExpressionConstant3Vector, -300, 700, constant=unreal.LinearColor(0.85, 0.88, 0.9, 1))
    base = node(mat, unreal.MaterialExpressionLinearInterpolate, -100, 650)
    connect(body, "", base, "A")
    connect(foam_color, "", base, "B")
    connect(shade, "Foam", base, "Alpha")
    rough_mix = node(mat, unreal.MaterialExpressionLinearInterpolate, -100, 800)
    foam_rough = node(mat, unreal.MaterialExpressionConstant, -300, 850, r=0.7)
    connect(shade, "Rough", rough_mix, "A")
    connect(foam_rough, "", rough_mix, "B")
    connect(shade, "Foam", rough_mix, "Alpha")

    MEL.connect_material_property(with_curvature(mat, wpo, 200, 1300), "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    MEL.connect_material_property(shade, "", unreal.MaterialProperty.MP_NORMAL)
    # Darken ruffled water a little more (less sky reflection, deeper colour).
    shade_mul = node(mat, unreal.MaterialExpressionOneMinus, 100, 900)
    dark_scale = node(mat, unreal.MaterialExpressionMultiply, 0, 900)
    dark_k = node(mat, unreal.MaterialExpressionConstant, -100, 950, r=0.45)
    connect(shade, "Dark", dark_scale, "A")
    connect(dark_k, "", dark_scale, "B")
    connect(dark_scale, "", shade_mul, "")
    darker = node(mat, unreal.MaterialExpressionMultiply, 200, 650)
    connect(base, "", darker, "A")
    connect(shade_mul, "", darker, "B")
    MEL.connect_material_property(darker, "", unreal.MaterialProperty.MP_BASE_COLOR)
    # Ruffled water also reflects less of the sky (specular occlusion), which is what makes a puff or a gust
    # front read as a dark patch at the low angles you see it from a boat.
    ao_scale = node(mat, unreal.MaterialExpressionMultiply, 0, 1050)
    ao_k = node(mat, unreal.MaterialExpressionConstant, -100, 1100, r=1.1)
    connect(shade, "Dark", ao_scale, "A")
    connect(ao_k, "", ao_scale, "B")
    ao = node(mat, unreal.MaterialExpressionOneMinus, 100, 1050)
    connect(ao_scale, "", ao, "")
    MEL.connect_material_property(ao, "", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    MEL.connect_material_property(rough_mix, "", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)


# ---------------------------------------------------------------- rain
# Rain v2 (docs/rain-v2/, RainV2.h): every new parameter's default gives back the old formula exactly (Tail 0.09, Fill
# 0.65, Jitter 0, MinPx 0, EdgeFade 0, SheetOn 0, SunGlint.w 0), so -SailingClassicRain, which sets none of them, is the old rain.
# Tools/rain/check_rain.py mirrors RAIN_CODE and holds that.
RAIN_CODE = """
float2 uv = UV * float2(Columns, 1.0);
float col = floor(uv.x);
float rnd = frac(sin(col * 12.9898 + 4.1) * 43758.5453);
float rnd2 = frac(sin(col * 78.233 + 1.7) * 12543.123);
float rnd3 = frac(sin(col * 39.346 + 7.3) * 23421.631);
// Gust sheets (Rain v2): the rain thickens on the side a gust is on (eight compass sectors round the camera, sampled
// from the wind field by ASailingEnvironment::UpdateRain, RainV2.h SectorFactors) and in bands travelling downwind.
float sheet = 1.0;
if (SheetOn > 0.5)
{
    float2 d = WP.xy - Cam.xy;
    float s = atan2(d.y, d.x) * (4.0 / 3.14159265);   // compass bearing (+X north, +Y east) in 45 deg sectors
    s = s < 0.0 ? s + 8.0 : s;
    float k0 = floor(s);
    float a = s - k0;
    float f[8] = { SheetA.x, SheetA.y, SheetA.z, SheetA.w, SheetB.x, SheetB.y, SheetB.z, SheetB.w };
    int i0 = ((int)k0) % 8;
    sheet = lerp(f[i0], f[(i0 + 1) % 8], a);
    float along = dot(WP.xy / 100.0, SheetWind.xy) - SheetWind.z;   // m along the wind; .z the sim clock's travel (RainV2.h SheetPhase)
    float band = sin(along * 6.2831853 / 55.0) * sin(along * 6.2831853 / 148.5 + 1.3);   // RainV2.h SheetLengthM, x2.7
    sheet *= 1.0 + SheetWind.w * band;
}
float fill = saturate(Fill * sheet);
float y = frac(uv.y * Stretch + T * Speed * (0.75 + 0.5 * rnd) + rnd2);
float streak = smoothstep(0.0, 0.015, y) * (1.0 - smoothstep(0.015, Tail, y));
streak *= lerp(1.0, smoothstep(0.0, 0.12, UV.y) * (1.0 - smoothstep(0.88, 1.0, UV.y)), EdgeFade);   // no rim against the sky when leaned
// No smear (Rain v2): a streak at least MinPx pixels across (its ink kept), so far streaks don't flicker under TAA.
float hw = 0.08;
float ink = 1.0;
if (MinPx > 0.0)
{
    float px = max(abs(ddx(uv.x)), abs(ddy(uv.x)));   // columns per pixel
    px = px > 2.0 ? 0.0 : px;   // the cylinder's UV seam (a jump of every column at once): not a real footprint
    hw = clamp(0.5 * MinPx * px, 0.08, 0.5);
    ink = 0.08 / hw;
}
float cx = 0.5 + Jitter * (rnd3 - 0.5) * (1.0 - 2.0 * hw);
float x = frac(uv.x);
float thin = smoothstep(cx - hw, cx, x) * (1.0 - smoothstep(cx, cx + hw, x));
return streak * thin * ink * step(1.0 - fill, rnd) * (0.5 + 0.5 * sheet);
"""

# Rain v2: rain between you and a low, clear sun goes silver (forward scatter, RainV2.h SunGlint: power 8, warm tint);
# SunGlint.xyz is toward the sun (map frame), .w the strength (0: none, the old rain).
RAIN_GLINT_CODE = """
float3 v = normalize(WP - Cam);
float g = SunGlint.w * pow(saturate(dot(v, SunGlint.xyz)), 8.0);
return RainColor.rgb + float3(1.0, 0.95, 0.86) * g;
"""

# Rain v2 light (docs/rain-v2/, RainV2.h StreakLift/StreakVeil): a drop is a small wide-angle lens that shows the bright sky,
# so a streak adds light. The translucent blend multiplies the emissive by the opacity again, so the old wiring (emissive =
# colour x streak, opacity = streak) added colour x streak^2 and took streak x background away: with the streak at most 0.35
# and the colour near the haze's grey every streak was a slightly darker line. With AddLight 1 the emissive is divided by
# the opacity's own share, so the streak adds RainColor x Lift x streak and dims what is behind it only by Veil x streak.
# AddLight 0 (the default, -SailingClassicRain) is the old wiring exactly.
RAIN_EMIT_CODE = """
return Lit * lerp(Op, Lift / max(Veil, 0.001), AddLight);
"""

RAIN_OPACITY_CODE = """
return Op * lerp(1.0, Veil, AddLight);
"""


def rain_light(mat, lit, op, x, y):
    """Rain v2: the emissive and opacity of a rain streak from its colour (lit) and coverage (op): RAIN_EMIT_CODE."""
    add = scalar(mat, "AddLight", 0.0, x - 250, y + 200)
    lift = scalar(mat, "Lift", 1.0, x - 250, y + 270)
    veil = scalar(mat, "Veil", 1.0, x - 250, y + 340)
    em = custom(mat, RAIN_EMIT_CODE, ["Lit", "Op", "AddLight", "Lift", "Veil"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, x, y)
    for a, b in ((lit, "Lit"), (op, "Op"), (add, "AddLight"), (lift, "Lift"), (veil, "Veil")):
        connect(a, "", em, b)
    alpha = custom(mat, RAIN_OPACITY_CODE, ["Op", "AddLight", "Veil"], unreal.CustomMaterialOutputType.CMOT_FLOAT1, x, y + 150)
    for a, b in ((op, "Op"), (add, "AddLight"), (veil, "Veil")):
        connect(a, "", alpha, b)
    MEL.connect_material_property(em, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.connect_material_property(alpha, "", unreal.MaterialProperty.MP_OPACITY)


def late_translucency(mat, required=False):
    """M_RainLate: drawn after motion blur and the temporal AA's history, so a thin streak moving its own length a frame
    is not averaged into a faint veil (-SailingRainLate, a test variant)."""
    try:
        mat.set_editor_property("translucency_pass", unreal.MaterialTranslucencyPass.MTP_AFTER_MOTION_BLUR)
    except Exception as e:   # the property's Python name differs: the variant is the plain material, say so
        if required:
            raise
        unreal.log_warning("M_RainLate: could not set the after-motion-blur pass (%s)" % e)


def build_rain(name="M_Rain", late=False):
    mat = new_material(name)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    if late:
        late_translucency(mat, required=True)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)
    uv = node(mat, unreal.MaterialExpressionTextureCoordinate, -800, 0)
    t = node(mat, unreal.MaterialExpressionTime, -800, 100)
    wp = node(mat, unreal.MaterialExpressionWorldPosition, -800, 1000)
    cam = node(mat, unreal.MaterialExpressionCameraPositionWS, -800, 1100)
    inputs = {"UV": uv, "T": t,
              "Columns": scalar(mat, "Columns", 180.0, -800, 200),
              "Stretch": scalar(mat, "Stretch", 3.0, -800, 300),
              "Speed": scalar(mat, "Speed", 2.2, -800, 400),
              "Tail": scalar(mat, "Tail", 0.09, -800, 500),
              "Fill": scalar(mat, "Fill", 0.65, -800, 600),
              "Jitter": scalar(mat, "Jitter", 0.0, -800, 700),
              "MinPx": scalar(mat, "MinPx", 0.0, -800, 800),
              "EdgeFade": scalar(mat, "EdgeFade", 0.0, -800, 850),
              "SheetOn": scalar(mat, "SheetOn", 0.0, -800, 900),
              "WP": wp, "Cam": cam,
              "SheetA": vector(mat, "SheetA", (1, 1, 1, 1), -800, 1200),
              "SheetB": vector(mat, "SheetB", (1, 1, 1, 1), -800, 1300),
              "SheetWind": vector(mat, "SheetWind", (1, 0, 0, 0), -800, 1400)}
    c = custom(mat, RAIN_CODE, list(inputs.keys()), unreal.CustomMaterialOutputType.CMOT_FLOAT1, -500, 100)
    # Vector parameters go into Custom nodes by their RGBA output: "" is RGB, and the code reads .w of SheetA, SheetB and
    # SheetWind (wired by "", the shader didn't compile and M_Rain drew nothing at all, v2 or classic: Dec 6 eye check).
    for name, n in inputs.items():
        connect(n, "RGBA" if name in ("SheetA", "SheetB", "SheetWind") else "", c, name)
    amount = scalar(mat, "Rain", 0.0, -500, 300)
    op = node(mat, unreal.MaterialExpressionMultiply, -250, 200)
    connect(c, "", op, "A")
    connect(amount, "", op, "B")
    tint = vector(mat, "RainColor", (0.55, 0.58, 0.62, 1), -500, 400)
    glint = vector(mat, "SunGlint", (0, 0, 1, 0), -500, 500)
    lit = custom(mat, RAIN_GLINT_CODE, ["RainColor", "SunGlint", "WP", "Cam"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -350, 450)
    for a, b in ((tint, "RainColor"), (glint, "SunGlint"), (wp, "WP"), (cam, "Cam")):
        connect(a, "RGBA" if b in ("RainColor", "SunGlint") else "", lit, b)
    rain_light(mat, lit, op, -100, 350)
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)


def build_rain_late():
    """M_RainLate: M_Rain drawn after motion blur (-SailingRainLate, Rain v2's TAA test)."""
    build_rain("M_RainLate", late=True)


# Rain v2 drop box (docs/rain-v2/, RainV2.h DropRelative; High and Ultra): one instanced quad per drop, placed here from
# its three seeds (per-instance custom data 0-2, set once) and DropShift (xyz: the fall and drift so far on the sim clock,
# wrapped by the CPU; w: the box, cm), the copy nearest the camera, stretched along DropDir (its motion), drawn 2.5 px
# wide inside 2 m and 1.5 px by 4 m (RainV2.h DropPixelsAt), a full-ink bright line that fades out by 6 m (drop look pass,
# Dec 8: a drop by the lens is a thin bright line that bends sky light to the eye; the old 0.3 cm ink rule left it unseen). Tools/rain/check_rain.py mirrors both texts.
RAIN_DROPS_WPO = """
float box = DropShift.w;
float3 rel = (frac((Seed * box + DropShift.xyz - Cam) / box + 0.5) - 0.5) * box;
float d = max(length(rel), 1.0);
float3 along = DropDir.xyz;
float3 across = cross(along, rel / d);
across = across / max(length(across), 1e-4);
float px = lerp(2.5, 1.5, smoothstep(200.0, 400.0, d));   // pixels across: 2.5 inside 2 m, the 1.5 floor by 4 m
float width = max(0.3, d * 0.0014 * px);
float2 q = UV - 0.5;
return Cam + rel + across * (q.x * width) + along * (q.y * 18.0) - WP;
"""

RAIN_DROPS_CODE = """
float box = DropShift.w;
float3 rel = WP - Cam;
float d = max(length(rel), 1.0);
float tent = saturate(1.0 - abs(UV.x - 0.5) * 2.0);
float head = lerp(0.3, 1.0, UV.y);
float3 a = abs(rel) / (0.5 * box);
float inside = 1.0 - smoothstep(0.85, 1.0, max(a.x, max(a.y, a.z)));
float nearFade = smoothstep(30.0, 80.0, d);
float farFade = 1.0 - smoothstep(400.0, 600.0, d);   // the few closest drops carry it: gone by 6 m
return tent * head * inside * nearFade * farFade;
"""


def build_rain_drops_late():
    build_rain_drops("M_RainDropsLate", late=True)


def build_rain_drops(name="M_RainDrops", late=False):
    """M_RainDrops (Rain v2 drop box, High and Ultra): unlit see-through drops placed by WPO from seeds and the sim clock."""
    mat = new_material(name)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    if late:
        late_translucency(mat, required=True)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    uv = node(mat, unreal.MaterialExpressionTextureCoordinate, -900, 0)
    shift = vector(mat, "DropShift", (0, 0, 0, 1200), -900, 300)
    seed = node(mat, unreal.MaterialExpressionAppendVector, -700, 500)
    sx = node(mat, unreal.MaterialExpressionPerInstanceCustomData, -1100, 450, data_index=0)
    sy = node(mat, unreal.MaterialExpressionPerInstanceCustomData, -1100, 520, data_index=1)
    sz = node(mat, unreal.MaterialExpressionPerInstanceCustomData, -1100, 590, data_index=2)
    sxy = node(mat, unreal.MaterialExpressionAppendVector, -900, 480)
    connect(sx, "", sxy, "A")
    connect(sy, "", sxy, "B")
    connect(sxy, "", seed, "A")
    connect(sz, "", seed, "B")
    wpo_inputs = {"UV": uv, "Seed": seed, "DropShift": shift,
                  "DropDir": vector(mat, "DropDir", (0, 0, -1, 0), -900, 650),
                  "WP": node(mat, unreal.MaterialExpressionWorldPosition, -900, 750),
                  "Cam": node(mat, unreal.MaterialExpressionCameraPositionWS, -900, 850)}
    wpo = custom(mat, RAIN_DROPS_WPO, list(wpo_inputs.keys()), unreal.CustomMaterialOutputType.CMOT_FLOAT3, -500, 600)
    for name, n in wpo_inputs.items():
        connect(n, "RGBA" if name in ("DropShift", "DropDir") else "", wpo, name)
    px_inputs = {"UV": uv, "DropShift": shift,
                 "WP": node(mat, unreal.MaterialExpressionWorldPosition, -900, 950),
                 "Cam": node(mat, unreal.MaterialExpressionCameraPositionWS, -900, 1050)}
    c = custom(mat, RAIN_DROPS_CODE, list(px_inputs.keys()), unreal.CustomMaterialOutputType.CMOT_FLOAT1, -500, 100)
    for name, n in px_inputs.items():
        connect(n, "RGBA" if name == "DropShift" else "", c, name)
    amount = scalar(mat, "Rain", 0.0, -500, 300)
    op = node(mat, unreal.MaterialExpressionMultiply, -250, 200)
    connect(c, "", op, "A")
    connect(amount, "", op, "B")
    tint = vector(mat, "RainColor", (0.55, 0.58, 0.62, 1), -500, 400)
    rain_light(mat, tint, op, -100, 350)
    MEL.connect_material_property(wpo, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)


# ---------------------------------------------------------------- rain curtains (W5b)
# Continuous rain. One periodic 3D volume with stable per-instance seeds, no scrolling surfaces.
CONTINUOUS_RAIN_WPO = """
float box = DropShift.w;
float sizeKey = frac(dot(Seed, float3(23.17, 45.31, 79.73)));
float weight = frac(dot(Seed, float3(67.51, 13.19, 31.47)));
// Integer traversals in 96 seconds keep the time wrap continuous and precision bounded.
float cycles = 30.0 + floor(sizeKey * 25.0);
float3 pos = Seed * box + DropShift.xyz;
pos.z -= box * frac(Flow.w * cycles);
// Neighbours in the advected field share an eddy. Its derivative changes direction
// gently without any per-frame random impulses. Flow.z advances 0.4 rad per wind metre.
float2 phase = 6.2831853 * float2(Seed.y + Seed.x, Seed.x - Seed.y) + Flow.z;
pos.xy += 0.12 * sin(phase);
float3 rel = (frac(pos / box + 0.5) - 0.5) * box;
float d = max(length(rel), 0.001);
float3 ray = rel / d;
float2 drift = Flow.xy + 0.048 * length(Flow.xy) * cos(phase);
float3 velocity = float3(drift, -cycles * box / 96.0) - EyeVelocity.xyz;
float3 tangent = velocity - ray * dot(ray, velocity);
float speed = max(length(tangent), 0.001);
float3 along = tangent / speed;
float3 across = cross(along, ray);
// Finite shutter, soft angular limit near the lens and a minimum footprint for AA.
float travel = speed / 160.0;
float limitM = d * 0.035;
float trail = travel * limitM / sqrt(travel * travel + limitM * limitM);
float diameter = lerp(0.001, 0.0035, sizeKey);
float width = max(diameter, d * 0.0018);
float fade = smoothstep(0.9, 2.2, d) * (1.0 - smoothstep(5.5, 7.9, d));
Ink = fade * lerp(0.28, 1.0, weight) * sqrt(diameter / width) * min(1.0, 0.12 / max(travel, 0.001));
float2 q = UV - 0.5;
return 100.0 * (rel + across * (q.x * width) + along * (q.y * (trail + width))) - PlaneOffset;
"""

CONTINUOUS_RAIN_ALPHA = """
float2 edge = abs(UV * 2.0 - 1.0);
float taper = (1.0 - smoothstep(0.0, 1.0, edge.x)) * (1.0 - smoothstep(0.25, 1.0, edge.y));
return min(0.24, 0.18 * Rain * Ink * taper);
"""


def build_rain_continuous():
    """Opt-in depth-tested rain. Ordinary alpha blending toward the weather light, no additive lift."""
    mat = new_material("M_RainContinuous")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    uv = node(mat, unreal.MaterialExpressionTextureCoordinate, -900, 0)
    seed = node(mat, unreal.MaterialExpressionAppendVector, -700, 400)
    xy = node(mat, unreal.MaterialExpressionAppendVector, -900, 400)
    for i, (target, pin) in enumerate(((xy, "A"), (xy, "B"), (seed, "B"))):
        connect(node(mat, unreal.MaterialExpressionPerInstanceCustomData, -1100, 400 + 100 * i, data_index=i),
                "", target, pin)
    connect(xy, "", seed, "A")
    # Subtract before the custom node demotes absolute map coordinates to floats.
    offset = node(mat, unreal.MaterialExpressionSubtract, -700, 800)
    connect(node(mat, unreal.MaterialExpressionWorldPosition, -1100, 800), "", offset, "A")
    connect(node(mat, unreal.MaterialExpressionCameraPositionWS, -1100, 1000), "", offset, "B")
    inputs = {"Seed": seed, "UV": uv, "PlaneOffset": offset,
              "DropShift": vector(mat, "DropShift", (0, 0, 0, 16), -900, 100),
              "Flow": vector(mat, "Flow", (0, 0, 0, 0), -900, 200),
              "EyeVelocity": vector(mat, "EyeVelocity", (0, 0, 0, 0), -900, 300)}
    f1 = unreal.CustomMaterialOutputType.CMOT_FLOAT1
    wpo = custom(mat, CONTINUOUS_RAIN_WPO, list(inputs), unreal.CustomMaterialOutputType.CMOT_FLOAT3,
                 -450, 200, extra_outputs=[("Ink", f1)])
    for key, value in inputs.items():
        connect(value, "RGBA" if key in ("DropShift", "Flow", "EyeVelocity") else "", wpo, key)
    ink = node(mat, unreal.MaterialExpressionVertexInterpolator, -250, 400)
    connect(wpo, "Ink", ink, "")
    alpha = custom(mat, CONTINUOUS_RAIN_ALPHA, ["UV", "Ink", "Rain"], f1, 0, 450)
    connect(uv, "", alpha, "UV")
    connect(ink, "", alpha, "Ink")
    connect(scalar(mat, "Rain", 0.0, -250, 550), "", alpha, "Rain")
    tint = vector(mat, "RainColor", (0.55, 0.58, 0.62, 1), -250, 650)
    for output, prop in ((wpo, unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET),
                         (alpha, unreal.MaterialProperty.MP_OPACITY), (tint, unreal.MaterialProperty.MP_EMISSIVE_COLOR)):
        if not MEL.connect_material_property(output, "", prop):
            raise RuntimeError(f"M_RainContinuous could not connect {prop}")
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)


RAIN_CURTAIN_CODE = """
// W5b: a storm's rain seen from afar: vertical cards facing the camera (ASailingEnvironment::UpdateRainCurtains), placed
// where the rain field (FStormRain, or a real day's radar) says it rains. Per instance: amount, foot, seed. Curtains are
// veils of falling rain from the cloud base to the water; feet are the spray and mist the downdraft throws up off the
// water ahead of them (the rain foot).
float alt = WP.z / 100.0;   // m above the water
// The rain slants a little across the card as it falls through the shear (the veils lean).
float u = UV.x + 0.12 * (1.0 - saturate(alt / max(Base, 1.0))) * (Seed - 0.5);
float edge = smoothstep(0.0, 0.3, u) * smoothstep(1.0, 0.7, u);
float x = u * 9.0 + Seed * 17.0;
float a;
if (Foot < 0.5)
{
    // Veils: soft streaks a few hundred metres apart, slowly changing, finer striations in them (what reads as falling
    // rain from a distance), the fall a faint ripple running down; a little denser toward the water.
    float veil = 0.55 + 0.45 * sin(x * 2.1 + sin(x * 0.7 + T * 0.05)) * sin(x * 0.37 + 1.3);
    //@RAIN_SHEETS@ docs/rain-sheets: gust sheets. Sheets.w < 0 (the default, -SailingRainSheets=0) keeps the veil above,
    // fixed to the card. Otherwise the veil is a field in the world that travels with the wind (RainV2.h CurtainVeilAt):
    // s = map position along the sheets' direction (Sheets.xy) - their travel (Sheets.z, the near layers' clock, wrapped to
    // SheetRepeat) + a slow bend by the cross-wind place (SheetShape.z m over SheetBendCell m: a band is a ragged arc), then
    // two sizes of 1D value noise on s (SheetShape.x and .y m cells, made whole over SheetRepeat so the wrap never jumps), on
    // the exact integer hash. veil = 0.55 (1 + depth b), b in [-1, 1] with mean 0: the old mean. SheetShape.w 1: debug paint.
    float gdebug = -1.0;
    if (Sheets.w >= 0.0)
    {
        float2 gm = WP.xy / 100.0;   // map metres
        float gc = dot(gm, float2(-Sheets.y, Sheets.x));
        float gk = gc / max(SheetBendCell, 1.0);
        float gki = floor(gk);
        float gkf = gk - gki;
        gkf = gkf * gkf * (3.0 - 2.0 * gkf);
        float gbend = lerp(BHASH(float2(gki, 2311.0)), BHASH(float2(gki + 1.0, 2311.0)), gkf);
        float gs = dot(gm, Sheets.xy) - Sheets.z + SheetShape.z * (2.0 * gbend - 1.0);
        float gna = max(floor(SheetRepeat / max(SheetShape.x, 1.0) + 0.5), 1.0);
        float ga = gs * gna / SheetRepeat;
        float gai = floor(ga);
        float gaf = ga - gai;
        gaf = gaf * gaf * (3.0 - 2.0 * gaf);
        gai -= gna * floor(gai / gna);
        float gai1 = gai + 1.0 >= gna ? 0.0 : gai + 1.0;
        float gva = lerp(BHASH(float2(gai, 211.0)), BHASH(float2(gai1, 211.0)), gaf);
        float gnb = max(floor(SheetRepeat / max(SheetShape.y, 1.0) + 0.5), 1.0);
        float gb = gs * gnb / SheetRepeat + 0.37;
        float gbi = floor(gb);
        float gbf = gb - gbi;
        gbf = gbf * gbf * (3.0 - 2.0 * gbf);
        gbi -= gnb * floor(gbi / gnb);
        float gbi1 = gbi + 1.0 >= gnb ? 0.0 : gbi + 1.0;
        float gvb = lerp(BHASH(float2(gbi, 1211.0)), BHASH(float2(gbi1, 1211.0)), gbf);
        float gband = clamp(3.0 * (0.6 * gva + 0.4 * gvb - 0.5), -1.0, 1.0);
        veil = 0.55 * (1.0 + Sheets.w * gband);
        gdebug = SheetShape.w > 0.5 ? 0.1 + 0.85 * (0.5 + 0.5 * gband) : -1.0;
    }
    //@RAIN_SHAFTS@ docs/rain-curtain-shafts: the finer striations are uneven shafts, different on every curtain. They were
    // a product of two sines (60 m and 127 m on every card, the seed only shifting the phase), which up to 32 curtains drew
    // as one picket fence along the horizon. Now two octaves of 1D value noise along the card (150 m and 45 m cells, on the
    // exact integer hash, the curtain's seed as the hash's second coordinate) on a slowly warped length, so the spacing
    // drifts: same mean 0.8, same spread (std ~0.1) and range (0.6-1.0) as before. ShaftGain scales it (0 = flat).
    float sm = u * 2200.0;   // m along the card (UpdateRainCurtains: 2,200 m wide)
    float sid = floor(Seed * 1000.0 + 0.5);
    sm += 35.0 * sin(sm * 0.0031 + Seed * 23.0);
    float sa = sm / 150.0;
    float sai = floor(sa);
    float saf = sa - sai;
    saf = saf * saf * (3.0 - 2.0 * saf);
    float sna = lerp(BHASH(float2(sai, sid)), BHASH(float2(sai + 1.0, sid)), saf);
    float sb = sm / 45.0 + 0.37;
    float sbi = floor(sb);
    float sbf = sb - sbi;
    sbf = sbf * sbf * (3.0 - 2.0 * sbf);
    float snb = lerp(BHASH(float2(sbi, sid + 1000.0)), BHASH(float2(sbi + 1.0, sid + 1000.0)), sbf);
    float striae = clamp(0.8 + 0.58 * ShaftGain * (0.6 * sna + 0.4 * snb - 0.5), 0.6, 1.0);
    float fall = 0.85 + 0.15 * sin(alt * 0.02 + T * 3.0 + x);
    float top = 1.0 - smoothstep(Base * 0.7, Base, alt);
    float low = 1.0 + 0.3 * exp(-max(alt, 0.0) / 150.0);
    a = Amount * 0.6 * veil * striae * fall * top * low * edge;
    // -SailingDebugRainSheets: the band field alone, strong, on every curtain that has rain (C++ paints it magenta).
    if (gdebug >= 0.0) a = Amount > 0.001 ? gdebug * top * edge : 0.0;
}
else
{
    // The foot: densest on the water, billowing outward.
    float low = exp(-max(alt, 0.0) / 55.0);
    float billow = 0.7 + 0.3 * sin(u * 23.0 + T * 0.4 + Seed * 9.0) * sin(u * 7.0 - T * 0.3);
    a = Amount * 0.55 * low * billow * edge;
    if (Sheets.w >= 0.0 && SheetShape.w > 0.5) a = 0.0;   // debug: the veils' bands alone
}
return saturate(a);
"""


def build_rain_curtain():
    """M_RainCurtain (W5b): lit translucent veils of rain and their foot, instanced, on the curved water."""
    mat = new_material("M_RainCurtain")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    inputs = {"UV": node(mat, unreal.MaterialExpressionTextureCoordinate, -900, 0),
              "WP": node(mat, unreal.MaterialExpressionWorldPosition, -900, 100),
              "T": node(mat, unreal.MaterialExpressionTime, -900, 200),
              "Base": scalar(mat, "RainBase", 750.0, -900, 300),
              "ShaftGain": scalar(mat, "ShaftGain", 1.0, -900, 800),   # -SailingRainShafts=<f>
              # docs/rain-sheets (RainV2.h): direction, travel, depth (-1: the old card-fixed veil) and the shape, set each
              # frame by ASailingEnvironment::UpdateRainCurtains; the defaults draw main's curtains.
              "Sheets": vector(mat, "Sheets", (1, 0, 0, -1), -900, 900),
              "SheetShape": vector(mat, "SheetShape", (200, 525, 300, 0), -900, 1000),
              "SheetRepeat": scalar(mat, "SheetRepeat", 12600.0, -900, 1100),
              "SheetBendCell": scalar(mat, "SheetBendCell", 3000.0, -900, 1200)}
    for k, (name, y) in enumerate((("Amount", 400), ("Foot", 500), ("Seed", 600))):
        inputs[name] = node(mat, unreal.MaterialExpressionPerInstanceCustomData, -900, y, data_index=k)
    c = custom(mat, BOAT_HASH_HLSL + RAIN_CURTAIN_CODE, list(inputs.keys()), unreal.CustomMaterialOutputType.CMOT_FLOAT1, -500, 200)
    # The code reads .w of Sheets and SheetShape: vector parameters go into Custom nodes by their RGBA output ("" is RGB,
    # and the Metal cook then fails and draws the default material: rain v2, Dec 6).
    for name, n in inputs.items():
        connect(n, "RGBA" if name in ("Sheets", "SheetShape") else "", c, name)
    color = vector(mat, "RainColor", (0.62, 0.64, 0.68, 1), -700, 0)
    # Storm sky fix: the curtain's share of the sun through the deck above it (per instance, 4th float); the sky light
    # under a storm deck is a fifth of the open sky's, so a curtain in full shade is about that dark.
    shade = node(mat, unreal.MaterialExpressionPerInstanceCustomData, -900, 700, data_index=3, const_default_value=1.0)
    lit = node(mat, unreal.MaterialExpressionLinearInterpolate, -500, 0, const_a=0.2, const_b=1.0)
    connect(shade, "", lit, "Alpha")
    tinted = node(mat, unreal.MaterialExpressionMultiply, -350, 0)
    connect(color, "", tinted, "A")
    connect(lit, "", tinted, "B")
    rough = node(mat, unreal.MaterialExpressionConstant, -500, 450, r=1.0)
    MEL.connect_material_property(tinted, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.connect_material_property(c, "", unreal.MaterialProperty.MP_OPACITY)
    MEL.connect_material_property(curvature(mat, -500, 650), "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)


RAIN_WALL_CODE = """
// docs/storm-gloom/: the rain wall (ASailingEnvironment::UpdateRainWall): one long card along the front under the core's
// leading edge, seen from ahead of the storm. The rain-laden air under the deck is grey and shadowed, not the lit horizon
// it read as: nearly opaque, densest at the water (the rain foot), thinning to nothing just under the shelf's base (Top,
// m), with broad slow shafts in it; its ends fade over a fifth of its length each.
float alt = WP.z / 100.0;   // m above the water
float edge = smoothstep(0.0, 0.2, UV.x) * smoothstep(1.0, 0.8, UV.x);
// docs/rain-curtain-shafts: the shafts are two octaves of 1D value noise along the wall (2.5 km and 900 m cells, exact
// integer hash, one fixed seed: there is one wall, and 57 is one whose mean over the wall is main's 0.85), not a product of
// two even sines; same mean, spread and range.
float wm = UV.x * 40000.0;   // m along the wall (UpdateRainWall: 40 km wide)
wm += 600.0 * sin(wm * 0.00019 + 1.3);
float wa = wm / 2500.0;
float wai = floor(wa);
float waf = wa - wai;
waf = waf * waf * (3.0 - 2.0 * waf);
float wna = lerp(BHASH(float2(wai, 57.0)), BHASH(float2(wai + 1.0, 57.0)), waf);
float wb = wm / 900.0 + 0.41;
float wbi = floor(wb);
float wbf = wb - wbi;
wbf = wbf * wbf * (3.0 - 2.0 * wbf);
float wnb = lerp(BHASH(float2(wbi, 1057.0)), BHASH(float2(wbi + 1.0, 1057.0)), wbf);
float shafts = clamp(0.85 + 0.44 * ShaftGain * (0.6 * wna + 0.4 * wnb - 0.5), 0.7, 1.0);
float top = 1.0 - smoothstep(Top * 0.75, Top, alt);
float low = 1.0 + 0.25 * exp(-max(alt, 0.0) / 120.0);
return saturate(Amount * 0.75 * shafts * top * low * edge);
"""


def build_rain_wall():
    """M_RainWall (docs/storm-gloom/): the grey air under a storm's deck seen from ahead, one instanced card. Unlit and
    unfogged: fogged, a card 3-7 km off is the height fog's inscatter (a lit, pale horizon), which is what it hides; its
    own light is the sun's illuminance (SkyAtmosphereLightIlluminance) times its share through the deck (per instance,
    from FWeatherMap::SunTransmittance), on a grey air lit mostly by the deck, brightening a little with distance for the
    shadowed haze in front of it."""
    mat = new_material("M_RainWall")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    mat.set_editor_property("use_translucency_vertex_fog", False)   # "Apply Fogging" off
    inputs = {"UV": node(mat, unreal.MaterialExpressionTextureCoordinate, -900, 0),
              "WP": node(mat, unreal.MaterialExpressionWorldPosition, -900, 100),
              "ShaftGain": scalar(mat, "ShaftGain", 1.0, -900, 900)}   # -SailingRainShafts=<f>
    for k, (name, y) in enumerate((("Amount", 200), ("Top", 300))):
        inputs[name] = node(mat, unreal.MaterialExpressionPerInstanceCustomData, -900, y, data_index=k)
    op = custom(mat, BOAT_HASH_HLSL + RAIN_WALL_CODE, list(inputs.keys()), unreal.CustomMaterialOutputType.CMOT_FLOAT1, -500, 200)
    for name, n in inputs.items():
        connect(n, "", op, name)
    lum_in = {"E": node(mat, unreal.MaterialExpressionSkyAtmosphereLightIlluminance, -900, 500),
              "Shade": node(mat, unreal.MaterialExpressionPerInstanceCustomData, -900, 600, data_index=2, const_default_value=0.0),
              "Dist": node(mat, unreal.MaterialExpressionPixelDepth, -900, 700),
              "Gloom": scalar(mat, "WallLum", 0.012, -900, 800)}
    lum = custom(mat, """// Grey, a little blue (the deck's light), lit by what of the sun gets through the deck, plus a floor for the deck's own
// glow; the shadowed haze in front lifts it with distance (to twice by 15 km).
float lit = Gloom * (0.6 + 2.4 * saturate(Shade));
float haze = 1.0 + saturate(Dist / 1500000.0);
return E * lit * haze * float3(0.92, 0.96, 1.04);""", list(lum_in.keys()), unreal.CustomMaterialOutputType.CMOT_FLOAT3, -500, 600)
    for name, n in lum_in.items():
        connect(n, "", lum, name)
    MEL.connect_material_property(lum, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.connect_material_property(op, "", unreal.MaterialProperty.MP_OPACITY)
    MEL.connect_material_property(curvature(mat, -500, 900), "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)


WATERSPOUT_CODE = """
// docs/waterspouts/ (storm plan O9): a waterspout's condensation funnel and the spray skirt at its foot, procedural tubes
// round its bent axis (ASailingEnvironment::UpdateWaterspouts). UV0 = (turns round it, signed by its spin; height share),
// UV1 = (opacity from FWaterspout::FunnelOpacityAt or the skirt's, seed). A funnel is a see-through tube of cloud: thin
// face-on, dense where its wall is seen edge-on (the edges read darker and solid, the middle shows the sky through), with
// spiral streaks wound round it turning with the spin. The skirt is a churning ring of spray, densest at the water.
float u = UV0.x, s = UV0.y;
float a = UV1.x, seed = UV1.y;
float ndv = abs(dot(normalize(N), normalize(V)));
float edge = saturate(0.3 + 0.7 * pow(1.0 - ndv, 1.5));
float body;
if (Skirt > 0.5)
{
    float churn = 0.55 + 0.45 * sin(6.2832 * (u * 7.0 - T * 0.9) + s * 5.0 + seed * 9.0) * sin(6.2832 * (u * 3.0 + T * 0.4) + seed * 4.0);
    float rag = 0.75 + 0.25 * sin(6.2832 * (u * 13.0 + T * 1.7) + s * 11.0);
    body = a * churn * rag * (0.55 + 0.45 * edge);
}
else
{
    // Streaks wound three times round over the height, drifting up the tube (the air spirals up); finer ones over them.
    float spiral = 0.6 + 0.4 * sin(6.2832 * (u * 3.0 + s * 9.0 - T * 0.5) + seed * 6.2832);
    float fine = 0.8 + 0.2 * sin(6.2832 * (u * 11.0 + s * 37.0 - T * 1.2) + seed * 17.0);
    body = a * edge * spiral * fine;
}
return saturate(body * Density);
"""


def build_waterspout():
    """M_Waterspout (docs/waterspouts/): the funnel and its spray skirt, lit translucent (grey cloud and white spray take the
    scene's light, the limited lightning flash with it), two-sided, on the curved water. Skirt (scalar, 0 or 1) switches the
    spray look; the C++ makes a dynamic instance with Skirt 1 for the skirt section."""
    mat = new_material("M_Waterspout")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE)
    mat.set_editor_property("two_sided", True)
    inputs = {"UV0": node(mat, unreal.MaterialExpressionTextureCoordinate, -900, 0),
              "UV1": node(mat, unreal.MaterialExpressionTextureCoordinate, -900, 100, coordinate_index=1),
              "N": node(mat, unreal.MaterialExpressionVertexNormalWS, -900, 200),
              "V": node(mat, unreal.MaterialExpressionCameraVectorWS, -900, 300),
              "T": node(mat, unreal.MaterialExpressionTime, -900, 400),
              "Skirt": scalar(mat, "Skirt", 0.0, -900, 500),
              "Density": scalar(mat, "Density", 0.7, -900, 600)}
    op = custom(mat, WATERSPOUT_CODE, list(inputs.keys()), unreal.CustomMaterialOutputType.CMOT_FLOAT1, -500, 200)
    for name, n in inputs.items():
        connect(n, "", op, name)
    # Cloud grey for the funnel, spray white for the skirt.
    funnel = vector(mat, "FunnelColor", (0.62, 0.64, 0.68, 1), -700, -100)
    spray = vector(mat, "SprayColor", (0.86, 0.88, 0.9, 1), -700, 0)
    col = node(mat, unreal.MaterialExpressionLinearInterpolate, -450, -50)
    connect(funnel, "", col, "A")
    connect(spray, "", col, "B")
    connect(inputs["Skirt"], "", col, "Alpha")
    rough = node(mat, unreal.MaterialExpressionConstant, -500, 450, r=1.0)
    MEL.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.connect_material_property(op, "", unreal.MaterialProperty.MP_OPACITY)
    MEL.connect_material_property(curvature(mat, -500, 750), "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)


def build_smoke():
    """M_Smoke (Graphics G8 Ultra showcase): an exhaust puff from APowerVesselActor::UpdateExhaust. Instanced spheres,
    lit translucent (volumetric, non-directional: cheap, and smoke has no surface to shade), shade and opacity per instance
    (custom data 0 and 1), the edge softened by the view angle so a puff reads as a blob of smoke, not a ball."""
    mat = new_material("M_Smoke")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_VOLUMETRIC_NON_DIRECTIONAL)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    shade = node(mat, unreal.MaterialExpressionPerInstanceCustomData, -900, 0, data_index=0, const_default_value=0.1)
    alpha = node(mat, unreal.MaterialExpressionPerInstanceCustomData, -900, 200, data_index=1, const_default_value=0.5)
    # Diesel soot is near black and brown-tinted; an outboard's haze a pale blue-grey (shade 0.6).
    col = node(mat, unreal.MaterialExpressionLinearInterpolate, -600, 0)
    connect(node(mat, unreal.MaterialExpressionConstant3Vector, -900, -150, constant=unreal.LinearColor(0.03, 0.028, 0.025, 1)), "", col, "A")
    connect(node(mat, unreal.MaterialExpressionConstant3Vector, -900, -80, constant=unreal.LinearColor(0.55, 0.58, 0.62, 1)), "", col, "B")
    connect(shade, "", col, "Alpha")
    fres = node(mat, unreal.MaterialExpressionFresnel, -900, 350, exponent=1.5, base_reflect_fraction=0.0)
    soft = node(mat, unreal.MaterialExpressionOneMinus, -650, 350)
    connect(fres, "", soft, "")
    op = node(mat, unreal.MaterialExpressionMultiply, -400, 250)
    connect(alpha, "", op, "A")
    connect(soft, "", op, "B")
    MEL.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(node(mat, unreal.MaterialExpressionConstant, -400, 450, r=1.0), "", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.connect_material_property(op, "", unreal.MaterialProperty.MP_OPACITY)
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)


def build_emissive():
    mat = new_material("M_Emissive")
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    # Navigation lights are drawn as instanced meshes (and the lightning bolt as a procedural mesh).
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    color = vector(mat, "Color", (1, 1, 1, 1), -500, 0)
    intensity = scalar(mat, "Intensity", 1.0, -500, 150)
    m = node(mat, unreal.MaterialExpressionMultiply, -250, 50)
    connect(color, "", m, "A")
    connect(intensity, "", m, "B")
    MEL.connect_material_property(m, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)


def build_gallery_materials():
    """The asset gallery's (docs/gallery-core/): M_GalleryWire, an unlit wireframe drawn over or instead of an asset's own
    materials (the engine's wireframe view is not in Shipping), and M_GalleryStudio, the studio cyclorama's mid grey."""
    wire = new_material("M_GalleryWire")
    wire.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    wire.set_editor_property("wireframe", True)
    wire.set_editor_property("two_sided", True)
    color = vector(wire, "Color", (0.25, 0.75, 1.0, 1), -500, 0)
    MEL.connect_material_property(color, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.recompile_material(wire)
    unreal.EditorAssetLibrary.save_loaded_asset(wire)
    studio = new_material("M_GalleryStudio")
    studio.set_editor_property("two_sided", True)
    grey = vector(studio, "Color", (0.18, 0.18, 0.18, 1), -500, 0)
    rough = node(studio, unreal.MaterialExpressionConstant, -500, 150, r=0.85)
    MEL.connect_material_property(grey, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.recompile_material(studio)
    unreal.EditorAssetLibrary.save_loaded_asset(studio)


def build_sail():
    mat = new_material("M_Sail")
    mat.set_editor_property("two_sided", True)
    color = vector(mat, "Color", (0.92, 0.91, 0.88, 1), -500, 0)
    rough = node(mat, unreal.MaterialExpressionConstant, -500, 150, r=0.65)
    MEL.connect_material_property(color, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)


def build_ghost():
    """M_Ghost: a translucent, two-sided, faintly glowing copy of a boat (replays: your last run beside you)."""
    mat = new_material("M_Ghost")
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE)
    color = vector(mat, "Color", (0.55, 0.8, 1.0, 1), -500, 0)
    opacity = scalar(mat, "Opacity", 0.38, -500, 150)
    glow = node(mat, unreal.MaterialExpressionMultiply, -250, 250)
    k = node(mat, unreal.MaterialExpressionConstant, -500, 300, r=0.25)
    connect(color, "", glow, "A")
    connect(k, "", glow, "B")
    MEL.connect_material_property(color, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(glow, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.connect_material_property(opacity, "", unreal.MaterialProperty.MP_OPACITY)
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)


SPRAY_CODE = """
// docs/spray/: one spray quad (AWaterSurface::UpdateSpray), stretched along its motion (quad x). Grain 1: a clump of
// droplets; 0.6: a sheet torn off the bow wave; 0: smooth mist.
// docs/near-water/ (Ultra audit 3): bow spray is millimetre drops, at a few metres points a pixel or two across that
// streak over a 1/60 s exposure (the quad's stretch), and a sheet breaks up into strands along its motion. The clumps were
// a disc of 3 cm dots over a soft veil and the sheets a smooth translucent flap: sprites.
// The quad's own position (the engine plane spans -50..50 cm; its UVs don't reach the material here).
float2 q = Local.xy / 50.0;
float2 Coord = q * 0.5 + 0.5;
float r = length(q);
float soft = saturate(1.0 - r);
soft *= soft;
float edge = saturate(1.25 - r);
// Drops: 9 x 6 jittered cells, a drop in about two thirds of them, each a sixth of its cell across.
float2 g = Coord * float2(9.0, 6.0) + Seed * 17.0;
float2 c = floor(g);
float2 f = frac(g) - 0.5;
float h = frac(sin(dot(c, float2(12.9898, 78.233))) * 43758.5453);
float2 o = float2(frac(h * 7.31), frac(h * 3.17)) - 0.5;
float drop = saturate((0.09 + 0.07 * h - length(f - 0.5 * o)) * 18.0) * step(0.35, h);
// Sheet: strands along its motion, seven across, each its own width and broken where it has torn.
float sy = Coord.y * 7.0 + Seed * 5.0;
float hb = frac(sin(floor(sy) * 91.7 + Seed * 13.1) * 43758.5453);
float band = abs(frac(sy) - 0.5);
float torn = smoothstep(0.25, 0.55, frac(Coord.x * (1.2 + 2.0 * hb) + hb * 3.7));
float strand = saturate((0.08 + 0.12 * hb - band) * 10.0) * torn * step(0.2, hb);
float t = saturate((Grain - 0.6) / 0.4);
// pc/ultra-spray (docs/ultra-spray; Ultra only, Fine 1 from AWaterSurface::UpdateSpray): what still read as sprites close up.
// - Mist was a smooth disc with a clean edge: torn into wisps by two octaves of value noise (it thins out, it has no rim).
// - A sheet's strands ran the quad's whole length: toward its ends they neck and bead into drops (a ligament breaking up,
//   Rayleigh-Plateau, beads about four strand widths apart), so a sheet reads as water tearing, not a striped flap.
[branch] if (Fine > 0.5)
{
    float2 mq = q * 2.2 + Seed * 9.3;
    float2 mi = floor(mq), mf = frac(mq);
    mf = mf * mf * (3.0 - 2.0 * mf);
    float m00 = frac(sin(dot(mi, float2(27.17, 113.9))) * 43758.5), m10 = frac(sin(dot(mi + float2(1, 0), float2(27.17, 113.9))) * 43758.5);
    float m01 = frac(sin(dot(mi + float2(0, 1), float2(27.17, 113.9))) * 43758.5), m11 = frac(sin(dot(mi + float2(1, 1), float2(27.17, 113.9))) * 43758.5);
    float n1 = lerp(lerp(m00, m10, mf.x), lerp(m01, m11, mf.x), mf.y);
    float2 mq2 = q * 5.7 + Seed * 3.1;
    float2 ni = floor(mq2), nf = frac(mq2);
    nf = nf * nf * (3.0 - 2.0 * nf);
    float k00 = frac(sin(dot(ni, float2(27.17, 113.9))) * 43758.5), k10 = frac(sin(dot(ni + float2(1, 0), float2(27.17, 113.9))) * 43758.5);
    float k01 = frac(sin(dot(ni + float2(0, 1), float2(27.17, 113.9))) * 43758.5), k11 = frac(sin(dot(ni + float2(1, 1), float2(27.17, 113.9))) * 43758.5);
    float n2 = lerp(lerp(k00, k10, nf.x), lerp(k01, k11, nf.x), nf.y);
    soft = saturate(1.0 - r) * smoothstep(0.3, 0.8, 0.6 * n1 + 0.4 * n2 + 0.35 * (1.0 - r) - 0.15);
    float ends = smoothstep(0.25, 0.85, abs(q.x));
    float bead = saturate((0.5 + 0.5 * cos((Coord.x * (9.0 + 8.0 * hb) + hb * 5.0) * 6.2831853) - 0.35) * 2.5);
    strand *= lerp(1.0, bead, ends);
}
float grainy = lerp(strand, drop, t) * edge + 0.1 * soft;
return saturate(Alpha * lerp(soft, grainy, saturate(Grain / 0.6)));
"""


# docs/gpu-spray/ (V6): M_SprayGpu's quads read their drop from the draw texture SailingSpray.usf's StepCS writes (SprayState:
# three texels a drop, 256 drops a row: centre cm from the mesh's anchor and alpha; half the quad along X in cm and grain;
# half along Y and seed). UV1.xy is the slot's column and row, UV0 its corner (-1..1). A dead drop's axes are zero: its quad collapses.
SPRAY_GPU_TEXELS = """// Keep both coordinates exact even in a half-precision vertex buffer.
int2 SlotB = int2(max(Index.xy, 0.0) + 0.5);
SlotB.x *= int(TexelsPerSlot + 0.5);
float4 T0 = SprayState.Load(int3(SlotB, 0));
float4 T1 = SprayState.Load(int3(SlotB + int2(1, 0), 0));
float4 T2 = SprayState.Load(int3(SlotB + int2(2, 0), 0));
"""

SPRAY_GPU_WPO = SPRAY_GPU_TEXELS + """// Every vertex sits at the mesh's anchor (AWaterSurface::RenderGpuSpray), so its offset is the corner's place from there.
return T0.xyz + Corner.x * T1.xyz + Corner.y * T2.xyz;
"""

SPRAY_GPU_OPACITY = SPRAY_GPU_TEXELS + """float Alpha = T0.w;
float Grain = T1.w;
float Seed = T2.w;
// M_Spray's quad: the engine plane's local position, -50..50 cm.
float3 Local = float3(Corner * 50.0, 0.0);
""" + SPRAY_CODE


def build_spray():
    """M_Spray (docs/spray/, High): spray as lit translucent quads facing the camera (AWaterSurface::UpdateSpray), per
    instance opacity, grain (droplet clump or mist) and seed. Water droplets scatter the sun forward: looking toward the
    sun the spray glows (a Henyey-Greenstein lobe of the sun's illuminance on the emissive)."""
    _build_spray("M_Spray", False)


def build_spray_gpu():
    """M_SprayGpu (docs/gpu-spray/, V6): M_Spray's look on the GPU spray's mesh (AWaterSurface::RenderGpuSpray), each quad
    placed by its world position offset from the draw texture SprayState."""
    _build_spray("M_SprayGpu", True)


def _build_spray(name, gpu):
    mat = new_material(name)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE)
    mat.set_editor_property("two_sided", True)
    if gpu:
        state = node(mat, unreal.MaterialExpressionTextureObjectParameter, -1300, 0, parameter_name="SprayState", texture=linear_default(),
                     sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
        index = node(mat, unreal.MaterialExpressionTextureCoordinate, -1300, 150, coordinate_index=1)
        stride = scalar(mat, "SprayTexelsPerSlot", 3.0, -1300, 350)
        corner = node(mat, unreal.MaterialExpressionTextureCoordinate, -1300, 250, coordinate_index=0)
        wpo = custom(mat, SPRAY_GPU_WPO, ["SprayState", "Index", "Corner", "TexelsPerSlot"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -900, -300)
        for n, pin in ((state, "SprayState"), (index, "Index"), (corner, "Corner"), (stride, "TexelsPerSlot")):
            connect(n, "", wpo, pin)
        MEL.connect_material_property(wpo, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
        inputs = {"SprayState": state, "Index": index, "Corner": corner, "TexelsPerSlot": stride}
        inputs["Fine"] = scalar(mat, "Fine", 0.0, -900, 400)   # 1 on Ultra (AWaterSurface::BeginGpuSpray's instance)
        c = custom(mat, SPRAY_GPU_OPACITY, list(inputs.keys()), unreal.CustomMaterialOutputType.CMOT_FLOAT1, -500, 200)
    else:
        mat.set_editor_property("used_with_instanced_static_meshes", True)
        inputs = {"Local": node(mat, unreal.MaterialExpressionLocalPosition, -900, 0)}
        for k, (pname, y) in enumerate((("Alpha", 100), ("Grain", 200), ("Seed", 300))):
            inputs[pname] = node(mat, unreal.MaterialExpressionPerInstanceCustomData, -900, y, data_index=k)
        inputs["Fine"] = scalar(mat, "Fine", 0.0, -900, 400)   # pc/ultra-spray: 1 on Ultra (AWaterSurface::UpdateSpray's instance)
        c = custom(mat, SPRAY_CODE, list(inputs.keys()), unreal.CustomMaterialOutputType.CMOT_FLOAT1, -500, 200)
    for pname, n in inputs.items():
        connect(n, "", c, pname)
    glow_in = {"V": node(mat, unreal.MaterialExpressionCameraVectorWS, -900, 500),
               "L": node(mat, unreal.MaterialExpressionSkyAtmosphereLightDirection, -900, 600),
               "E": node(mat, unreal.MaterialExpressionSkyAtmosphereLightIlluminance, -900, 700)}
    glow = custom(mat, """// Forward scattering (g = 0.75) of the sun through the drops toward the camera (V points at the camera).
float mu = dot(-V, L);
float hg = (1.0 - 0.5625) / pow(max(1.5625 - 1.5 * mu, 1e-3), 1.5) / 12.566;
return E * 0.35 * hg;""", list(glow_in.keys()), unreal.CustomMaterialOutputType.CMOT_FLOAT3, -500, 600)
    for name, n in glow_in.items():
        connect(n, "", glow, name)
    color = node(mat, unreal.MaterialExpressionConstant3Vector, -500, 0, constant=unreal.LinearColor(0.86, 0.9, 0.92, 1))
    rough = node(mat, unreal.MaterialExpressionConstant, -500, 450, r=0.25)
    # docs/spray-backlit/: lit as mist lying over the water, by a normal mostly up and leaning to the eye (as M_FarCap's
    # caps), not by the quad's own. Every quad is turned to the camera, so with a low sun behind the camera it faced the sun
    # square on: full Lambert sun, six times what the foam lying on the sea gets (sin 9 deg), and orange at that height, so the
    # crest spume lay on the sea as tan-brown veils beside white foam (BEN-PC's Gulf Mistral soak and its film A/B, inputs
    # 87776685: gone with -SailingNoSpray, the same whichever side the sun). A cloud of drops sends little of the sun back
    # toward it (the Henyey-Greenstein lobe below is the forward light); lit like the foam, it takes the foam's colour.
    # UpNormal 0 (-SailingClassicSprayLight) is the old facing.
    mat.set_editor_property("tangent_space_normal", False)
    nrm_in = {"V": node(mat, unreal.MaterialExpressionCameraVectorWS, -900, 800),
              "UpNormal": scalar(mat, "UpNormal", 1.0, -900, 900)}
    nrm = custom(mat, """// V: the quad's facing (to the camera).
return normalize(lerp(V, float3(V.xy * 0.4, 1.0), saturate(UpNormal)));""", list(nrm_in.keys()), unreal.CustomMaterialOutputType.CMOT_FLOAT3, -500, 800)
    for name, n in nrm_in.items():
        connect(n, "", nrm, name)
    MEL.connect_material_property(color, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.connect_material_property(nrm, "", unreal.MaterialProperty.MP_NORMAL)
    MEL.connect_material_property(glow, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.connect_material_property(c, "", unreal.MaterialProperty.MP_OPACITY)
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)


# docs/water-sinehash: the one hash the water-surface materials share (each custom node is its own HLSL function, so each
# prepends it): Hoskins' hash12 ("Hash without Sine"). Sine hashes fed hundreds of thousands of radians lost their range
# reduction on the PC's GPU and drew straight-edged foam planes.
HASH12_HLSL = """// docs/water-sinehash: the water's hashes are Hoskins' hash12 ("Hash without Sine"). A sine hash fed hundreds of thousands of
// radians lost its range reduction on the PC's GPU and drew straight-edged foam planes; this one keeps to frac and multiplies.
#define WHASH12(p3_) frac(((p3_).x + (p3_).y + 2.0 * dot(p3_, (p3_).yzx + 33.33)) * ((p3_).z + dot(p3_, (p3_).yzx + 33.33)))
#define WHASH(c_) WHASH12(frac(float3((c_).xyx) * 0.1031))
#define WHASH13(p3_) frac(((p3_).x + (p3_).y + 2.0 * dot(p3_, (p3_).zyx + 31.32)) * ((p3_).z + dot(p3_, (p3_).zyx + 31.32)))
#define WHASH3(c_) WHASH13(frac((c_) * 0.1031))
"""

BOAT_HASH_HLSL = """// docs/water-sinehash (#863 puddle): the boat surfaces hash their cells with an exact integer hash (iq's, on the rounded cell
// index). hash12 multiplies two terms near 70 before its frac, so the one-ulp difference fast maths leaves between two cells'
// copies of a shared corner (a "+ float2(1, 0)" folded into the seed) flipped the corner's value: every cell edge stepped and
// the decks drew square cells. Integer maths can't be reassociated. Every input here is a cell index (or a multiple of one).
#define BH_Q(u_) (1103515245u * (((u_) >> 1u) ^ (u_).yx))
#define BH_N(u_) (1103515245u * (BH_Q(u_).x ^ (BH_Q(u_).y >> 3u)))
#define BHASHU(u_) (float(BH_N(u_) >> 8) * (1.0 / 16777216.0))
#define BHASH(c_) BHASHU(uint2(int2(floor((c_) + 0.5))))
#define BHASH3(c_) BHASHU(uint2(int2(floor((c_).xy + 0.5))) ^ uint2(uint(int(floor((c_).z + 0.5))) * 2654435761u, 0u))
"""

FAR_CAP_CODE = HASH12_HLSL + r"""
// docs/far-cap-sprites/ (far-caps option B): a far whitecap standing on the water, an upright quad turned to the camera.
// The instance's pivot is its slot (AWaterSurface::UpdateFarCaps), lifted to the crests (Lift: 0.6 Hs, cm); each 4 s life it hops a few metres (a hash of its seed
// and the life) and lives with the tile's probability (ProbA/ProbB, fixed at the life's start), rising and falling as 1.6 sin clamped at 1 (mean 0.7937),
// faded by the sprites' share (AWaterSurface::FarCapSpriteWeight, M_WaterV4's FCS_W: keep them in step). A dead or
// faded cap collapses to its pivot (no pixels). Returns the offset to the vertex's place, and in Live (out) how alive.
float ep = Time / 4.0 + Seed * 7.13;
float age = frac(ep);
float n = floor(ep);
float h1 = WHASH(float2(Seed * 91.7, n));
float h2 = WHASH(float2(Seed * 37.3, n + 3.1));
float h3 = WHASH(float2(Seed * 53.9, n + 7.7));
float3 P = Pivot + float3((h2 - 0.5) * 1200.0, (h3 - 0.5) * 1200.0, Lift - 45.0);   // (the pivot stands 45 cm up: AWaterSurface::UpdateFarCaps)
// Storm water step 1: it drifts downwind at 2 m/s through its life with the waves (MPC_World.Wind: the way it blows), as
// M_WaterV4's flecks do.
P.xy += WindDir.xy * (age * 800.0);
float3 toCam = Cam - P;
float dist = max(length(toCam.xy) / 100.0, 1.0);
float w = smoothstep(300.0, 400.0, dist) * (1.0 - smoothstep(1100.0, 1250.0, dist)) * (1.0 - smoothstep(0.05, 0.14, (toCam.z / 100.0) / dist));
w = max(w, DebugAll);
// (Decided at the life's start: begun before SwitchT, ProbA, and none on a slot a rebuild added; since, ProbB.)
float Prob = (n - Seed * 7.13) * 4.0 < SwitchT ? (Born > 0.5 ? 0.0 : ProbA) : ProbB;
Live = step(h1, max(Prob, DebugAll)) * w * saturate(1.6 * sin(3.14159265 * age));
float2 side = normalize(float2(-toCam.y, toCam.x) + float2(1e-4, 0.0));
// (Storm water step 1: 1.45 times as wide, so the ragged top below, which keeps two thirds of the old outline, carries the
// same cover.)
float width = Size * 217.5 * (0.8 + 0.4 * h2), height = Size * CapH * 100.0 * (0.8 + 0.4 * h3);   // (Size: fewer, bigger caps past the slot budget)
float k = Live > 1e-3 ? 1.0 : 0.0;
float3 v = P + k * (float3(side * (Local.x / 100.0) * width, 0.0) + float3(0.0, 0.0, (Local.y / 100.0 + 0.5) * height));
return v - WP;
"""


def build_far_cap():
    """M_FarCap (docs/far-cap-sprites/, High and Ultra): the far whitecaps as upright sprites (AWaterSurface::UpdateFarCaps):
    lit translucent foam, its life and its share of the caps (against M_WaterV4's flecks) computed per vertex."""
    mat = new_material("M_FarCap")
    # Masked, its cover dithered (the temporal AA resolves it): translucent, the caps standing on the far water drew only
    # where the land or the sky was behind them, a ghost over the water at a low eye.
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    # (Raw positions, all in the render's world: the pivot's TransformPosition doesn't take the map's origin.)
    wp = MEL.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -1400, 0)
    cam = MEL.create_material_expression(mat, unreal.MaterialExpressionCameraPositionWS, -1400, 100)
    zero = node(mat, unreal.MaterialExpressionConstant3Vector, -1600, 200, constant=unreal.LinearColor(0, 0, 0, 0))
    piv = node(mat, unreal.MaterialExpressionTransformPosition, -1400, 200)
    piv.set_editor_property("transform_source_type", unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_LOCAL)
    piv.set_editor_property("transform_type", unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_WORLD)
    connect(zero, "", piv, "")
    inputs = {"Local": node(mat, unreal.MaterialExpressionLocalPosition, -1400, 300), "Pivot": piv, "WP": wp, "Cam": cam,
              "Seed": node(mat, unreal.MaterialExpressionPerInstanceCustomData, -1400, 400, data_index=0),
              "ProbA": scalar(mat, "ProbA", 0.0, -1400, 500), "ProbB": scalar(mat, "ProbB", 0.0, -1600, 500),
              "SwitchT": scalar(mat, "SwitchT", 0.0, -1600, 550),
              "Born": node(mat, unreal.MaterialExpressionPerInstanceCustomData, -1600, 400, data_index=1), "CapH": scalar(mat, "CapH", 0.3, -1400, 600),
              "Lift": scalar(mat, "Lift", 0.0, -1600, 650), "DebugAll": scalar(mat, "DebugAll", 0.0, -1600, 750), "Size": scalar(mat, "Size", 1.0, -1600, 850),
              "Time": node(mat, unreal.MaterialExpressionTime, -1400, 700)}
    wind = node(mat, unreal.MaterialExpressionCollectionParameter, -1600, 950)   # Storm water step 1: the caps drift with it
    wind.set_editor_property("collection", world_collection())
    wind.set_editor_property("parameter_name", "Wind")
    inputs["WindDir"] = wind
    c = custom(mat, FAR_CAP_CODE, list(inputs.keys()), unreal.CustomMaterialOutputType.CMOT_FLOAT3, -900, 200,
               extra_outputs=(("Live", unreal.CustomMaterialOutputType.CMOT_FLOAT1),))
    for name, n in inputs.items():
        connect(n, "", c, name)
    MEL.connect_material_property(c, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    vi = node(mat, unreal.MaterialExpressionVertexInterpolator, -600, 400)
    connect(c, "Live", vi, "")
    uv = node(mat, unreal.MaterialExpressionTextureCoordinate, -600, 550)
    # Storm water step 1: a breaking crest seen from the side is a ragged line of tumbling heaps, not a smooth oval (a band
    # of smooth ovals read as floes): seven heaps along it, each its own height (0.35-1 of the cap's, mean 0.675).
    shape = custom(mat, """// A cap seen from the side: densest low in the middle, thinning out to its ends and up into its spray.
float x = 2.0 * UV.x - 1.0, y = 2.0 * UV.y - 1.0;
float hk = 0.35 + 0.65 * frac(sin(floor(UV.x * 7.0) * 91.7 + Seed * 13.1) * 4375.5);
return saturate(Live) * saturate(1.0 - x * x) * sqrt(saturate(1.0 - (y / hk) * (y / hk))) * 0.9;""", ["UV", "Live", "Seed"], unreal.CustomMaterialOutputType.CMOT_FLOAT1, -300, 450)
    connect(uv, "", shape, "UV")
    connect(vi, "", shape, "Live")
    connect(node(mat, unreal.MaterialExpressionPerInstanceCustomData, -600, 650, data_index=0), "", shape, "Seed")
    # Storm water step 1: each cap its own brightness (0.55-1, a hash of its seed and life, as M_WaterV4's flecks), dimming
    # as it ages through its life (to 60% at the end): one even white across a band of caps read as floes of ice. The cover
    # (the dither) is untouched: AWaterSurface's tiles still carry Monahan's.
    color = custom(mat, HASH12_HLSL + """float ep = Time / 4.0 + Seed * 7.13;
float br = 0.55 + 0.45 * WHASH(float2(Seed * 17.9, floor(ep) + 5.3));
// docs/blow-sea/: in a blow (StormWater, AWaterSurface) the caps keep more of their white, as M_WaterV4's do (0.6 of the shortfall).
br = lerp(br, 1.0 - 0.6 * (1.0 - br), StormWater);
return float3(0.85, 0.88, 0.9) * br * (1.0 - 0.4 * frac(ep));""", ["Seed", "Time", "StormWater"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -300, 0)
    connect(node(mat, unreal.MaterialExpressionPerInstanceCustomData, -600, -50, data_index=0), "", color, "Seed")
    connect(node(mat, unreal.MaterialExpressionTime, -600, -120), "", color, "Time")
    connect(scalar(mat, "StormWater", 0.0, -600, -180), "", color, "StormWater")
    rough = node(mat, unreal.MaterialExpressionConstant, -300, 150, r=0.6)
    MEL.connect_material_property(color, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    # Lit as foam lying on the water (mostly up, leaning to the eye), not by the quad's own normal: turned to the camera
    # in the vertex shader, half the caps were lit from behind.
    mat.set_editor_property("tangent_space_normal", False)
    cv = node(mat, unreal.MaterialExpressionCameraVectorWS, -600, 50)
    nrm = custom(mat, "return normalize(float3(V.xy * 0.4, 1.0));", ["V"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -300, 80)
    connect(cv, "", nrm, "V")
    MEL.connect_material_property(nrm, "", unreal.MaterialProperty.MP_NORMAL)
    dither = node(mat, unreal.MaterialExpressionMaterialFunctionCall, -100, 450)
    dither.set_editor_property("material_function", unreal.load_asset(
        "/Engine/Functions/Engine_MaterialFunctions02/Utility/DitherTemporalAA"))
    connect(shape, "", dither, "Alpha Threshold")
    MEL.connect_material_property(dither, "", unreal.MaterialProperty.MP_OPACITY_MASK)
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)


BOW_WAVE_CODE = HASH12_HLSL + r"""
// Spray hull (docs/spray-hull): the bow wave's curl (ASailboatPawn::UpdateBowWave). UV: x across the sheet (0 at the hull,
// 1 out on the sea), y along the bow (0 at the stem). Vertex colour: R the lip (speed), G the crest's rise, B Ultra's detail, A the fade.
// Green-dark water thinning out to nothing where it meets the sea, a white crest along the shoulder and the lip, broken
// by bubbly noise that runs aft with the water.
float u = UV.x, t = UV.y;
float2 q = WP.xy / 9.0 + float2(Time * 0.7, 0.0);
float2 qi = floor(q), qf = frac(q);
qf = qf * qf * (3.0 - 2.0 * qf);
float h00 = WHASH(qi + float2(12.99, 78.23)), h10 = WHASH(qi + float2(1, 0) + float2(12.99, 78.23));
float h01 = WHASH(qi + float2(0, 1) + float2(12.99, 78.23)), h11 = WHASH(qi + float2(1, 1) + float2(12.99, 78.23));
float nz = lerp(lerp(h00, h10, qf.x), lerp(h01, h11, qf.x), qf.y);
// bow-curl-crest: the crest line where the sheet tops over (just off the hull) is a bright white lip of torn foam, broken
// up by the noise and thicker at speed; the sheet below it stays a clear film. Typed literals throughout (Metal's
// ray-tracing hit shaders reject FP64: #203).
// (Mac gate on #206: the lip read as one even line.) A coarser noise along it, running aft with the water, tears it into
// clumps and gaps: a clump widens the crest and wanders it off the hull, a gap leaves only the clear sheet.
float2 q2 = WP.xy / 34.0 + float2(Time * 0.45, 3.7);
float2 ci = floor(q2), cf = frac(q2);
cf = cf * cf * (3.0f - 2.0f * cf);
float c00 = WHASH(ci + float2(39.35, 11.13)), c10 = WHASH(ci + float2(1, 0) + float2(39.35, 11.13));
float c01 = WHASH(ci + float2(0, 1) + float2(39.35, 11.13)), c11 = WHASH(ci + float2(1, 1) + float2(39.35, 11.13));
float nc = lerp(lerp(c00, c10, cf.x), lerp(c01, c11, cf.x), cf.y);
float clump = smoothstep(0.45f, 0.85f, nc);
float gap = smoothstep(0.18f, 0.42f, nc + 0.25f * (nz - 0.5f));
// Bow wave 3 (docs/bow-wave/; Breaking 1, set by the pawn while AWaterSurface::BowWave3On): from about 5 kn the crest
// breaks. The PC's bow-facing stills of bow wave 2 (Nov 26) showed a lip a few centimetres wide, more gap than foam, that
// hardly read from 7 m: the crest's rise (G) falls off quickly aft of the stem, so the lip's foam seldom passed half.
// Near her hull speed a J/22 spills a white crest just aft of the stem, torn into clumps, and the broken water tumbles
// down the wave's outer face in streaks running aft. brk follows the lip (R: none under 4 kn, 0.8 at 6 kn, full by
// 7): the crest holds its white further aft (G x 2.2), widens and stands a little further out, most of its gaps close,
// it is torn by a fine streaky noise (cells about 3 cm across and 13 long, drifting aft), and the face outboard of it
// carries streaks of the same. Offline (this code in numpy on the J/22's sheet) the white past half is a band about 2 cm
// wide on average over the sheet's length at 6 kn and 7 cm at 7 kn, against none before. Breaking 0 is the sheet exactly
// as before.
float brk = Breaking * smoothstep(0.1f, 0.6f, VC.r);
float2 bq = float2(u * 16.0f, t * 9.0f - Time * 5.0f);
float2 bi = floor(bq), bf = frac(bq);
bf = bf * bf * (3.0f - 2.0f * bf);
float b00 = WHASH(bi + float2(27.17, 91.31)), b10 = WHASH(bi + float2(1, 0) + float2(27.17, 91.31));
float b01 = WHASH(bi + float2(0, 1) + float2(27.17, 91.31)), b11 = WHASH(bi + float2(1, 1) + float2(27.17, 91.31));
float nb = lerp(lerp(b00, b10, bf.x), lerp(b01, b11, bf.x), bf.y);
gap = lerp(gap, 0.65f + 0.35f * gap, brk);
float rise = lerp(VC.g, saturate(VC.g * 2.2f), brk);
float crest = exp(-pow((u - 0.16f - 0.05f * clump - 0.04f * brk) / (0.06f + 0.08f * clump + 0.08f * brk), 2.0f)) * rise;
float lipLine = crest * gap * (0.4f + 0.45f * VC.r + 0.5f * clump + 0.6f * brk) * smoothstep(0.25f, 0.6f, nz + 0.35f * VC.r + 0.3f * brk)
    * lerp(1.0f, 0.55f + 0.6f * nb, brk);
float foam = saturate(lipLine * 1.4f + crest * gap * 0.25f * nz + (1.0f - u) * 0.12f * VC.r * nz);
float face = smoothstep(0.16f, 0.26f, u) * (1.0f - smoothstep(0.4f, 0.7f, u));
foam = saturate(foam + 0.9f * brk * rise * face * smoothstep(0.45f, 0.85f, nb) * (0.5f + 0.5f * gap));
// A thin film of moving water, not a body: mostly the sky's reflection (Fresnel: clear from above, mirror-like at grazing
// angles, strongest along the curling top edge), a faint dark-water tint, gone where it meets the sea and soft at its root.
float fres = 0.04f + 0.96f * pow(1.0f - saturate(abs(dot(normalize(N), normalize(V)))), 5.0f);
fres = saturate(fres * (1.0f + 1.5f * crest));
// pc/ultra-spray (docs/ultra-spray; Ultra only: vertex colour B, ASailboatPawn::UpdateBowWave). Close up the lip read as one
// soft white tube. Water torn off a bow runs aft in streaks a couple of centimetres wide and some tens long, and throws
// drops off its edge: the lip is cut into streaks running aft with the water, flecked outboard by drops, and the clear
// film carries the same flow lines in its reflection. (UV: u across, about 0.6 m; t along the bow, about 1.4 m.)
[branch] if (VC.b > 0.5f)
{
    float2 sq = float2(u * 30.0f, t * 3.0f - Time * 2.5f);
    float2 si = floor(sq), sf = frac(sq);
    sf = sf * sf * (3.0f - 2.0f * sf);
    float s00 = WHASH(si + float2(41.3, 289.1)), s10 = WHASH(si + float2(1, 0) + float2(41.3, 289.1));
    float s01 = WHASH(si + float2(0, 1) + float2(41.3, 289.1)), s11 = WHASH(si + float2(1, 1) + float2(41.3, 289.1));
    float ns = lerp(lerp(s00, s10, sf.x), lerp(s01, s11, sf.x), sf.y);
    float streak = smoothstep(0.4f, 0.8f, ns);
    foam = saturate(foam * lerp(0.25f, 1.35f, streak));
    float2 dq = float2(u * 80.0f, t * 20.0f - Time * 7.0f);
    float2 dc = floor(dq), df = frac(dq) - 0.5f;
    float dh = WHASH(dc + float2(12.9898, 78.233));
    float fleck = saturate((0.16f - length(df - 0.3f * (float2(frac(dh * 7.31f), frac(dh * 3.17f)) - 0.5f))) * 14.0f) * step(0.72f, dh);
    float outboard = smoothstep(0.12f, 0.22f, u) * (1.0f - smoothstep(0.3f, 0.5f, u)) * VC.g * (0.3f + 0.7f * VC.r);
    foam = max(foam, fleck * outboard);
    fres = saturate(fres * lerp(0.6f, 1.4f, ns));
}
Rough = lerp(0.02f, 0.45f, foam);
Opacity = saturate(VA * (1.0f - smoothstep(0.45f, 1.0f, u)) * (0.16f + 0.6f * fres + 0.85f * foam));
return lerp(float3(0.01f, 0.018f, 0.016f), float3(0.92f, 0.94f, 0.93f), foam);
"""


def build_bow_wave():
    """M_BowWave (docs/spray-hull): the bow wave's curl standing off each side of the bow, a lit translucent sheet of water
    with a foam crest (ASailboatPawn::UpdateBowWave builds the mesh on the waves each frame). Breaking (bow wave 3,
    docs/bow-wave/): 1 breaks the crest white at speed; the pawn sets it on its material instance, 0 is the old sheet."""
    mat = new_material("M_BowWave")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE)
    mat.set_editor_property("two_sided", True)
    ins = {"UV": node(mat, unreal.MaterialExpressionTextureCoordinate, -900, 0),
           "VC": node(mat, unreal.MaterialExpressionVertexColor, -900, 100),
           "VA": None,
           "WP": node(mat, unreal.MaterialExpressionWorldPosition, -900, 250),
           "Time": node(mat, unreal.MaterialExpressionTime, -900, 400),
           "N": node(mat, unreal.MaterialExpressionVertexNormalWS, -900, 500),
           "V": node(mat, unreal.MaterialExpressionCameraVectorWS, -900, 600),
           "Breaking": scalar(mat, "Breaking", 0.0, -900, 700)}
    c = custom(mat, BOW_WAVE_CODE, list(ins.keys()), unreal.CustomMaterialOutputType.CMOT_FLOAT3, -500, 100,
               extra_outputs=[("Rough", unreal.CustomMaterialOutputType.CMOT_FLOAT1), ("Opacity", unreal.CustomMaterialOutputType.CMOT_FLOAT1)])
    for name, n in ins.items():
        connect(ins["VC"] if name == "VA" else n, "A" if name == "VA" else "", c, name)
    MEL.connect_material_property(c, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(c, "Rough", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.connect_material_property(c, "Opacity", unreal.MaterialProperty.MP_OPACITY)
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)


def build_terrain():
    """Terrain colored by the vertex colors the terrain builder computes (mud, clay and sand banks, rock, grass,
    woods), with world-space variation so large areas don't look flat."""
    mat = new_material("M_Terrain")
    vc = node(mat, unreal.MaterialExpressionVertexColor, -800, 0)
    pos = node(mat, unreal.MaterialExpressionWorldPosition, -800, 200)
    code = """
float3 p = P * 0.01;
float n = sin(p.x * 0.11 + sin(p.y * 0.07) * 2.0) * sin(p.y * 0.13 + sin(p.x * 0.05) * 2.0);
float m = sin(p.x * 1.3 + p.y * 0.7) * sin(p.y * 1.7 - p.x * 0.4);
// Graphics G2: finer mottling (gravel, tufts, bare patches) so a bank isn't flat paint up close.
float f = sin(p.x * 4.1 + sin(p.y * 3.3) * 1.7) * sin(p.y * 4.7 + sin(p.x * 2.9) * 1.9) * sin(p.x * 9.3 - p.y * 7.1);
float3 col = C * (0.88 + 0.12 * n + 0.05 * m) * (0.93 + 0.07 * f);
// marseille-look (Land 1, the garrigue): on the pale limestone (the vertex colour's, LakeTerrainActor::BuildChunk) the
// Calanques' bedding, a band every 0.6-1.2 m of height bent by the face, and their vertical joints, dark and a few
// centimetres wide; on the scrub, rounded bushes 1-2 m across over the bare ground between them.
if (Land > 0.5)
{
    float lum = min(C.r, min(C.g, C.b));
    float rock = saturate((lum - 0.40) * 6.0);
    float z = P.z * 0.01;
    float bed = 0.5 + 0.5 * sin(z * 6.3 + sin(p.x * 0.9 + p.y * 0.7) * 1.6 + 0.8 * f);
    float joint = 1.0 - smoothstep(0.0, 0.05, abs(sin(p.x * 1.3 + p.y * 1.7 + sin(z * 0.9) * 0.5)));
    col = lerp(col, col * (0.84 + 0.16 * bed) * (1.0 - 0.4 * joint), rock);
    float2 cell = floor(p.xy / 1.7);
    float2 hsh = float2(WHASH((cell) + float2(127.1, 311.7)), WHASH((cell) + float2(269.5, 183.3)));
    float2 ctr = (cell + 0.25 + 0.5 * hsh) * 1.7;
    float r = length(p.xy - ctr) / (0.45 + 0.4 * hsh.y);
    float bush = (1.0 - smoothstep(0.75, 1.0, r)) * step(0.35, hsh.x) * (1.0 - rock) * saturate((0.33 - lum) * 8.0);
    col = lerp(col, float3(0.07, 0.09, 0.045) * (0.8 + 0.4 * hsh.y), bush * 0.8);
}
// The wet band: banks are dark and glossy from the water up the swash, about half a metre (ragged); just under the
// surface the bed takes the water's olive cast.
float h = (P.z - WaterZ) * 0.01;
// pc/shore-residential (docs/near-shore-audit, gap 3): a mown lawn isn't one flat green. On the grass (green over red in
// the vertex colour, a metre and more above the water): mowing stripes 2.5 m wide, each 40 m block mown its own way,
// and drier, yellower patches a few metres across where the sprinklers don't reach.
{
    float grassK = saturate((C.g - C.r) * 30.0) * smoothstep(0.8, 1.4, h) * (1.0 - Land);
    float2 blk = floor(p.xy / 40.0);
    float ang = 6.2831853 * WHASH((blk) + float2(41.3, 97.1));
    float stripe = step(0.5, frac(dot(p.xy, float2(cos(ang), sin(ang))) / 5.0));
    float dry = smoothstep(0.35, 0.85, 0.5 + 0.5 * sin(p.x * 0.31 + sin(p.y * 0.23) * 2.3) * sin(p.y * 0.37 + sin(p.x * 0.19) * 1.9) + 0.15 * f);
    float3 lawn = col * (0.94 + 0.12 * stripe);
    lawn = lerp(lawn, lawn * float3(1.25, 1.12, 0.7), dry * 0.55);
    col = lerp(col, lawn, grassK);
}
// (Realism audit 10: the margin read as pale dry clay to the water. Now wetter and a little higher, and the first few
// centimetres over the water carry a green-brown film of algae and silt, the line a reservoir's edge always has.)
float wet = (1.0 - smoothstep(0.05, 0.6 + 0.2 * n + 0.08 * f, h)) * CA;    // CA: open water within 14 m (Graphics G6)
float under = smoothstep(0.0, -0.35, h);
col = lerp(col, col * 0.5, wet);
float film = (1.0 - smoothstep(0.02, 0.10 + 0.04 * f, h)) * step(-0.05, h) * CA;
col = lerp(col, col * float3(0.62, 0.74, 0.46), film * 0.8);
col = lerp(col, col * float3(0.55, 0.6, 0.45), under);
// Feedback #29 (the cream glow on shaded banks at the waterline, bridge and wooded stations): at 0.32 the whole wet band
// was a near mirror, and a glossy face's sky reflection is not shadowed. Where the bank grass, a bush or the bridge
// shades the band (Lumen doesn't see the grass), a bank face turned toward the bright sky round the sun still mirrored it:
// a soft cream blob sitting on the waterline, brightest in the shade, gone under overcast or an hour later. Water stands
// only on the near-flat swash and drains off a sloping face, which stays damp and dull: gloss now only where the
// ground is within about 15 deg of level (N: the chunk's vertex normal, world space on the procedural mesh), and even
// there a touch less than a puddle's.
float flatK = smoothstep(0.88, 0.97, N.z);
float wetRough = lerp(0.62, 0.38, flatK);
Rough = lerp(0.92, wetRough, wet * (1.0 - under));
// Realism audit 1023 item 8 (pc/far-shore): past the 250 m where LakeTerrainActor::PlaceReeds' bank grass and weed stop
// drawing, a grassy bank met the water as a clean lawn. Here the same band, from the waterline to about a metre up, is
// painted as the rank grass, sedge and dead stems it stands for: darker and more olive than mown grass, in ragged clumps a
// few metres across, matte. It fades in from 180 to 260 m (across the plants' cull) on the shore cells (CA): pale sand, rock and
// riprap keep their own colour, and some stretches of bank stay bare.
float dist = length(P - Cam) * 0.01;
float bandTop = 0.95 + 0.3 * n + 0.12 * m;
float lumC = dot(C.rgb, float3(0.3, 0.59, 0.11));
float soil = 1.0 - saturate((lumC - 0.38) * 6.0);      // not pale sand, limestone or riprap
float rank = CA * soil * step(-0.03, h) * (1.0 - smoothstep(bandTop - 0.3, bandTop, h)) * smoothstep(180.0, 260.0, dist);
float clump = 0.5 + 0.5 * sin(p.x * 0.9 + sin(p.y * 0.6) * 2.0) * sin(p.y * 1.1 + sin(p.x * 0.7) * 2.0);
float3 weed = lerp(float3(0.045, 0.062, 0.022), float3(0.12, 0.105, 0.05), saturate(0.65 * clump + 0.2 * f + 0.1));
float cover = rank * smoothstep(-0.55, -0.1, n + 0.4 * m) * (0.75 + 0.25 * saturate(n + 0.6));    // in long patches: some banks stay bare
col = lerp(col, weed, cover);
Rough = lerp(Rough, 0.95, cover);
// Wet world (docs/wet-world/, Tools/envloop/wet-world/wet_world.py GROUND): rain darkens the land and glosses the flats, puddles
// in steady rain (MPC_World.Wetness). Low tier and the garrigue keep M_Terrain, so it rains on them too.
{
    float wtGrass = saturate((C.g - C.r) * 30.0) * (1.0 - Land);
    float3 base = col;
    float rough = Rough;
    float dark = lerp(0.42, 0.22, wtGrass);
    float rwet = lerp(0.35, 0.55, wtGrass);
    float wtNz = N.z;
    float wtLow = saturate(0.5 + 0.35 * m + 0.3 * f);
    float wtBare = 1.0 - wtGrass;
    float wtDry = 1.0 - under;
""" + W.GROUND + """
    col = base;
    Rough = rough;
}
// A shallow sheet leaves the sand darker as it recedes. Only Bimini beach
// vertices have the second coordinate set. Cottages and foliage leave it zero.
// The garrigue (Marseille) keeps M_Terrain, not M_Ground, so its banks take the same wash where open water is near (CA):
// M_WaterV4 climbs every bank with each wave (shore_wash.WATER_VERTEX), and here the bank showed no wet band or foam where
// the water had been (docs/shore-garrigue-wash). The sand's damp sheet stays Bimini's.
[branch] if ((BeachUV.y > 1.5 || (Land > 0.5 && CA > 0.01)) && ShoreWash.w > 0.0 && h > -0.02 && h < 0.85)
{
    float2 swXY = p.xy;
    float swClock = ShoreWash.x, swTp = max(ShoreWash.y, 0.5), swH = ShoreWash.z;
    float swOn = ShoreWash.w;
    float swLace = smoothstep(0.18, 0.78, 0.46 + 0.37 * f + 0.27 * m);
    float damp = (1.0 - smoothstep(0.06, 0.24 + 0.44 * swH + 0.05 * m, h)) * smoothstep(0.005, 0.08, swH) * step(1.5, BeachUV.y);
    col *= lerp(float3(1,1,1), float3(0.62,0.57,0.46), damp);
    Rough = lerp(Rough, 0.52, damp);
""" + shore_wash.bank("h", "N.z", "col", "Rough", "swLace", "(0.5 + 0.5 * m)") + """
}
return col;
"""
    c = custom(mat, HASH12_HLSL + code, ["C", "CA", "P", "WaterZ", "Land", "Cam", "N", "Wetness", "ShoreWash", "BeachUV"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -400, 100,
               extra_outputs=[("Rough", unreal.CustomMaterialOutputType.CMOT_FLOAT1)])
    connect(node(mat, unreal.MaterialExpressionTextureCoordinate, -800, 1000), "", c, "BeachUV")
    connect(node(mat, unreal.MaterialExpressionCollectionParameter, -800, 900, collection=world_collection(), parameter_name="ShoreWash"), "", c, "ShoreWash")
    connect(wetness_param(mat, -800, 750), "", c, "Wetness")
    connect(node(mat, unreal.MaterialExpressionVertexNormalWS, -800, 650), "", c, "N")
    connect(vc, "", c, "C")
    connect(vc, "A", c, "CA")
    connect(pos, "", c, "P")
    wz = node(mat, unreal.MaterialExpressionCollectionParameter, -800, 350)
    wz.set_editor_property("collection", world_collection())
    wz.set_editor_property("parameter_name", "WaterZ")
    connect(wz, "", c, "WaterZ")
    land = node(mat, unreal.MaterialExpressionCollectionParameter, -800, 450)
    land.set_editor_property("collection", world_collection())
    land.set_editor_property("parameter_name", "Land")
    connect(land, "", c, "Land")
    connect(node(mat, unreal.MaterialExpressionCameraPositionWS, -800, 550), "", c, "Cam")
    MEL.connect_material_property(c, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(c, "Rough", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.connect_material_property(curvature(mat, -400, 450), "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)


def build_far_weed():
    """M_FarWeed (pc/far-shore-relief, realism audit 1023 item 8): the far shore's weed and low scrub, SM_Reeds_4's ragged
    cards along the waterline from 250 m to about a kilometre (LakeTerrainActor::PlaceReeds). Two-sided, matte, dark at
    the foot and olive to straw at the tips in clumps; dithered in from 120 to 170 m (past where its cards would read as cards;
    the bank grass is a pixel or two tall by then)."""
    mat = world_material("M_FarWeed")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    mat.set_editor_property("two_sided", True)
    code = """
float3 p = WP * 0.01;
float h = saturate((WP.z - WaterZ) * 0.01 / 1.6);
float2 q = p.xy / 3.0;
float2 qi = floor(q), qf = frac(q);
qf = qf * qf * (3.0 - 2.0 * qf);
float a00 = frac(sin(dot(qi, float2(12.99, 78.23))) * 43758.5), a10 = frac(sin(dot(qi + float2(1, 0), float2(12.99, 78.23))) * 43758.5);
float a01 = frac(sin(dot(qi + float2(0, 1), float2(12.99, 78.23))) * 43758.5), a11 = frac(sin(dot(qi + float2(1, 1), float2(12.99, 78.23))) * 43758.5);
float clump = lerp(lerp(a00, a10, qf.x), lerp(a01, a11, qf.x), qf.y);
// (#285's Mac gate: near-black at the foot and unbroken, it read as a low hedge. The foot is lit now, a little, and the run
// breaks into clumps a metre or two long with gaps between: a weed margin is broken and lets the water show through.)
float3 green = lerp(float3(0.05, 0.064, 0.028), float3(0.09, 0.105, 0.045), h);
float3 straw = lerp(float3(0.075, 0.068, 0.038), float3(0.17, 0.15, 0.085), h);
// (pc/weed-tops: the gaps came from a 1.7 m grid, each clump cut square at its ends: a box. Now smooth noise along the
// strip against a threshold that rises with height, so each clump narrows to a ragged top and the gaps open upward.)
float gs = (p.x + p.y) / 1.3;
float gi = floor(gs), gf = frac(gs);
gf = gf * gf * (3.0 - 2.0 * gf);
float gn = lerp(frac(sin(gi * 41.3) * 43758.5), frac(sin((gi + 1.0) * 41.3) * 43758.5), gf);
gn = 0.7 * gn + 0.3 * frac(sin(floor(gs * 4.0) * 17.7) * 43758.5);
float gap = step(0.22 + 0.45 * h * h, gn);
Fade = smoothstep(120.0, 170.0, length(WP - Cam) * 0.01) * gap;
float3 col = lerp(green, straw, smoothstep(0.55, 0.9, clump) * 0.7);
// Wet world (docs/wet-world/): the gust waves run along the far banks as light on the bent grass (colour only: no motion here).
float2 pwXY = p.xy;
float2 pwDir = Wind.xy;
float pwU = Wind.z;
float pwT = T;
float pwTravel = Travel;
float pwOn = PlantOn;
""" + W.GUST + W.SHEEN_CODE + """
return col;
"""
    c = custom(mat, code, ["WP", "Cam", "WaterZ", "Wind", "T", "PlantOn", "Travel"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -500, 0,
               extra_outputs=[("Fade", unreal.CustomMaterialOutputType.CMOT_FLOAT1)])
    connect(node(mat, unreal.MaterialExpressionCollectionParameter, -800, 600, collection=world_collection(), parameter_name="GustTravel"), "", c, "Travel")
    connect(node(mat, unreal.MaterialExpressionCollectionParameter, -800, 300, collection=world_collection(), parameter_name="Wind"), "", c, "Wind")
    connect(node(mat, unreal.MaterialExpressionTime, -800, 400), "", c, "T")
    connect(node(mat, unreal.MaterialExpressionCollectionParameter, -800, 500, collection=world_collection(), parameter_name="PlantWind"), "", c, "PlantOn")
    connect(node(mat, unreal.MaterialExpressionWorldPosition, -800, 0), "", c, "WP")
    connect(node(mat, unreal.MaterialExpressionCameraPositionWS, -800, 100), "", c, "Cam")
    wz = node(mat, unreal.MaterialExpressionCollectionParameter, -800, 200)
    wz.set_editor_property("collection", world_collection())
    wz.set_editor_property("parameter_name", "WaterZ")
    connect(wz, "", c, "WaterZ")
    MEL.connect_material_property(c, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(node(mat, unreal.MaterialExpressionConstant, -300, 150, r=0.92), "", unreal.MaterialProperty.MP_ROUGHNESS)
    dither = node(mat, unreal.MaterialExpressionMaterialFunctionCall, -200, 300)
    dither.set_editor_property("material_function", unreal.load_asset("/Engine/Functions/Engine_MaterialFunctions02/Utility/DitherTemporalAA"))
    connect(c, "Fade", dither, "Alpha Threshold")
    MEL.connect_material_property(dither, "", unreal.MaterialProperty.MP_OPACITY_MASK)
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)


# Shore plants in the wind (docs/wet-world/, storm plan item 4). The vertex side: every point of a blade turns about its
# clump's foot (the instance's pivot: TransformPosition of the local origin; ObjectPositionWS is the bounds centre on
# instances) by wet_world.py's BEND, in the gust waves of its GUST. PLANT_WPO's inputs: WPm (map-frame position, m), WPr and
# Piv (render-frame position and pivot, cm), Cam (render frame, cm), Wind, T, PlantOn.
PLANT_WPO = HASH12_HLSL + """
float2 pwXY = WPm.xy * 0.01;
float2 pwDir = normalize(Wind.xy + float2(1e-4, 0.0));
float pwU = Wind.z * (1.0 + 0.5 * Wind.w);
float pwT = T;
float pwTravel = Travel;
float pwH = (WPr.z - Piv.z) * 0.01;
float pwRand = WHASH(floor(Piv.xy * 0.01 * 4.0));
float pwDist = length(WPr - Cam) * 0.01;
float pwOn = PlantOn;
float pwRange = Range;
""" + W.GUST + W.BEND + """
return pwOff * 100.0;
"""

# The pixel side: the blade's colour darker toward its foot, the gust waves' sheen, and a little gloss when wet.
PLANT_PIXEL = """
float2 pwXY = WPm.xy * 0.01;
float2 pwDir = normalize(Wind.xy + float2(1e-4, 0.0));
float pwU = Wind.z * (1.0 + 0.5 * Wind.w);
float pwT = T;
float pwTravel = Travel;
float pwOn = PlantOn;
float3 col = Col * lerp(0.6, 1.0, saturate((WPr.z - Piv.z) * 0.01 / 0.8));
""" + W.GUST + W.SHEEN_CODE + """
col *= 1.0 - 0.12 * saturate(Wetness.y);
// -SailingDebugFlip (PlantWind 2): the wind twins draw magenta, so a still shows which plants carry the bend.
col = pwOn > 1.5 ? float3(1.0, 0.0, 1.0) : col;
Rough = lerp(R, min(R, 0.4), saturate(Wetness.x));
return col;
"""


def plant_inputs(mat, x, y):
    """The nodes PLANT_WPO and PLANT_PIXEL read: name -> (node, output)."""
    piv = node(mat, unreal.MaterialExpressionTransformPosition, x, y,
               transform_source_type=unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_LOCAL,
               transform_type=unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_WORLD)
    connect(node(mat, unreal.MaterialExpressionConstant3Vector, x - 200, y, constant=unreal.LinearColor(0, 0, 0, 0)), "", piv, "")
    mpc = world_collection()
    return {
        "WPm": (node(mat, unreal.MaterialExpressionWorldPosition, x, y + 100), ""),
        # Render-frame position and camera (heights and distances only): MaterialExpressionWorldPosition straight, no RenderOrigin.
        "WPr": (MEL.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, x, y + 200), ""),
        "Piv": (piv, ""),
        "Cam": (MEL.create_material_expression(mat, unreal.MaterialExpressionCameraPositionWS, x, y + 300), ""),
        "Wind": (node(mat, unreal.MaterialExpressionCollectionParameter, x, y + 400, collection=mpc, parameter_name="Wind"), ""),
        "T": (node(mat, unreal.MaterialExpressionTime, x, y + 500), ""),
        "PlantOn": (node(mat, unreal.MaterialExpressionCollectionParameter, x, y + 600, collection=mpc, parameter_name="PlantWind"), ""),
        "Wetness": (wetness_param(mat, x, y + 700), ""),
        "Travel": (node(mat, unreal.MaterialExpressionCollectionParameter, x, y + 800, collection=mpc, parameter_name="GustTravel"), ""),
        "Range": (node(mat, unreal.MaterialExpressionCollectionParameter, x, y + 900, collection=mpc, parameter_name="PlantWindRange"), ""),
    }


def plant_wind(mat, col_node, col_out, rough_node, rough_out, x=-1400, y=0):
    """Wires a plant material: WPO from PLANT_WPO, base colour and roughness through PLANT_PIXEL."""
    ins = plant_inputs(mat, x, y)
    wpo = custom(mat, PLANT_WPO, ["WPm", "WPr", "Piv", "Cam", "Wind", "T", "PlantOn", "Travel", "Range"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, x + 500, y)
    for k in ("WPm", "WPr", "Piv", "Cam", "Wind", "T", "PlantOn", "Travel", "Range"):
        connect(ins[k][0], ins[k][1], wpo, k)
    pix = custom(mat, PLANT_PIXEL, ["WPm", "WPr", "Piv", "Wind", "T", "PlantOn", "Wetness", "Travel", "Col", "R"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, x + 500, y + 400,
                 extra_outputs=[("Rough", unreal.CustomMaterialOutputType.CMOT_FLOAT1)])
    for k in ("WPm", "WPr", "Piv", "Wind", "T", "PlantOn", "Wetness", "Travel"):
        connect(ins[k][0], ins[k][1], pix, k)
    connect(col_node, col_out, pix, "Col")
    connect(rough_node, rough_out, pix, "R")
    MEL.connect_material_property(pix, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(pix, "Rough", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.connect_material_property(wpo, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    mat.set_editor_property("max_world_position_offset_displacement", W.PLANT_MAX_WPO_CM)


SHORE_FOLDER = "/Game/World/Shore"


def build_shore_plants():
    """Shore plants in the wind (docs/wet-world/). M_ShorePlant and its MI_PlantWind_<slot> (the cattails, rushes and bank
    grass of Tools/blender/build_reeds.py: the MI_World_Reed/ReedHead colours, ShorePlants.cpp swaps them in); M_ShoreFoliageWind
    and an MI_ShoreWind_<x> twin of every Poly Haven foliage instance MI_Shore_<x> import_shore.py made (the club's grass and
    ferns: same textures); M_BlownLeaf/M_BlownLeafEarly, a gust's burst of leaves (BlownLeaves.cpp)."""
    mat = world_material("M_ShorePlant")
    col = vector(mat, "Color", (0.17, 0.21, 0.08, 1), -900, -300)
    rough = scalar(mat, "Roughness", 0.75, -900, -200)
    plant_wind(mat, col, "RGB", rough, "")
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    for slot in ("Reed", "ReedHead"):
        c, r = WORLD_LIBRARY[slot][0], WORLD_LIBRARY[slot][1]
        path = f"{WORLD_FOLDER}/MI_PlantWind_{slot}"
        mi = unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else \
            ASSETS.create_asset(f"MI_PlantWind_{slot}", WORLD_FOLDER, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        MEL.set_material_instance_parent(mi, mat)
        MEL.set_material_instance_vector_parameter_value(mi, "Color", unreal.LinearColor(c[0], c[1], c[2], 1.0))
        MEL.set_material_instance_scalar_parameter_value(mi, "Roughness", r)
        MEL.update_material_instance(mi)
        unreal.EditorAssetLibrary.save_loaded_asset(mi)

    # The club's Poly Haven grass and ferns: their parent's texture parameters (import_shore.py parent()), each default of
    # its own sampler type (#542), plus the wind. Skipped where the shore pieces were never imported.
    grey = unreal.load_asset(f"{SHORE_FOLDER}/Textures/T_Shore_LinearWhite")
    if grey:
        fol = world_material("M_ShoreFoliageWind")
        fol.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
        fol.set_editor_property("two_sided", True)
        def sample(pname, sampler, default, y):
            e = node(fol, unreal.MaterialExpressionTextureSampleParameter2D, -900, y, parameter_name=pname, texture=default)
            e.set_editor_property("sampler_type", sampler)
            return e
        base = sample("BaseColor", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, unreal.load_asset("/Engine/EngineResources/DefaultTexture"), -600)
        nrm = sample("Normal", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL, unreal.load_asset("/Engine/EngineMaterials/DefaultNormal"), -400)
        rgh = sample("Roughness", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE, grey, -200)
        alpha = sample("Alpha", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE, grey, 0)
        MEL.connect_material_property(nrm, "RGB", unreal.MaterialProperty.MP_NORMAL)
        MEL.connect_material_property(alpha, "R", unreal.MaterialProperty.MP_OPACITY_MASK)
        plant_wind(fol, base, "RGB", rgh, "R", y=200)
        MEL.recompile_material(fol)
        unreal.EditorAssetLibrary.save_loaded_asset(fol)
        twins = 0
        for asset in unreal.EditorAssetLibrary.list_assets(SHORE_FOLDER, recursive=False):
            name = asset.split(".")[-1]
            if not name.startswith("MI_Shore_"):
                continue
            src = unreal.load_asset(asset)
            parent = src.get_editor_property("parent") if src else None
            if not parent or parent.get_name() != "M_ShoreFoliage":
                continue
            twin_name = "MI_ShoreWind_" + name[len("MI_Shore_"):]
            twin_path = f"{SHORE_FOLDER}/{twin_name}"
            twin = unreal.load_asset(twin_path) if unreal.EditorAssetLibrary.does_asset_exist(twin_path) else \
                ASSETS.create_asset(twin_name, SHORE_FOLDER, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
            MEL.set_material_instance_parent(twin, fol)
            for pname in ("BaseColor", "Normal", "Roughness", "Alpha"):
                tex = MEL.get_material_instance_texture_parameter_value(src, pname)
                if tex:
                    MEL.set_material_instance_texture_parameter_value(twin, pname, tex)
            MEL.update_material_instance(twin)
            unreal.EditorAssetLibrary.save_loaded_asset(twin)
            twins += 1
        unreal.log(f"Shore plants: M_ShoreFoliageWind and {twins} MI_ShoreWind_* twins")
    else:
        unreal.log_warning("Shore plants: no /Game/World/Shore (import_shore.py not run): the club's grass keeps still")

    # M_BlownLeaf moved to build_blown_leaves (its own step: MATERIALS_ONLY=build_blown_leaves).


BLOWN_LEAF_CODE = """
// Blown leaves, second design (docs/wet-world/blown-leaves.md): a piece on the engine's 1 m plane, which BlownLeaves.cpp
// turns to face the camera and stretches along its motion on screen by one frame's travel (a dash the eye can follow).
// A pointed oval with a soft rim; per instance Pale (0 the dark top, 1 the pale underside: the tumble's flash) and Fade.
// Unlit and translucent: the light is the rain's (LeafLight, set beside RainColor in UpdateRainLight: dims at dusk, takes
// the limited flash), so it never goes black under a storm deck the way a lit two-sided card did.
float2 q = UV * 2.0 - 1.0;
float hw = pow(saturate(1.0 - q.x * q.x), 0.7);
float edge = abs(q.y) - hw;
float op = saturate(-edge / 0.18);
float3 tone = lerp(Dark, PaleTone, saturate(Pale));
float3 c = tone * Light;
c = Debug > 0.5 ? float3(2.0, 0.0, 2.0) : c;
// The after-motion-blur pass draws without the depth test (UE 5.8 TranslucentRendering: bDepthTest is off for it), so a
// piece behind the sail, the mast, the hull or a trunk fades out here where the scene is nearer than it (soft over 40 cm).
float hidden = saturate((SceneZ - PixelZ) / 40.0 + 0.5);
Opacity = op * saturate(Fade) * hidden;
return c;
"""


def build_blown_leaf(name, late):
    """M_BlownLeaf (late: drawn after motion blur and the temporal AA, so a small fast piece is neither smeared by the blur nor
    averaged away by the history) and M_BlownLeafEarly (the ordinary translucency pass, -SailingLeafEarly compares)."""
    leaf = world_material(name)
    if late:
        late_translucency(leaf)
    leaf.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    leaf.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    leaf.set_editor_property("two_sided", True)
    leaf.set_editor_property("used_with_nanite", False)
    # Vector parameters go into Custom nodes by their RGBA output (the rain's Dec 6 gotcha), and the code reads only .rgb.
    inputs = {"UV": node(leaf, unreal.MaterialExpressionTextureCoordinate, -900, 0),
              "Pale": node(leaf, unreal.MaterialExpressionPerInstanceCustomData, -900, 100, data_index=0, const_default_value=0.0),
              "Fade": node(leaf, unreal.MaterialExpressionPerInstanceCustomData, -900, 200, data_index=1, const_default_value=1.0),
              "Dark": vector(leaf, "LeafDark", (0.035, 0.05, 0.02, 1), -900, 300),
              "PaleTone": vector(leaf, "LeafPale", (0.30, 0.36, 0.24, 1), -900, 400),
              "Light": vector(leaf, "LeafLight", (1.0, 1.0, 1.0, 1), -900, 500),
              "Debug": scalar(leaf, "Debug", 0.0, -900, 600),
              "SceneZ": node(leaf, unreal.MaterialExpressionSceneDepth, -900, 700),
              "PixelZ": node(leaf, unreal.MaterialExpressionPixelDepth, -900, 800)}
    c = custom(leaf, BLOWN_LEAF_CODE, list(inputs.keys()), unreal.CustomMaterialOutputType.CMOT_FLOAT3, -500, 200,
               extra_outputs=[("Opacity", unreal.CustomMaterialOutputType.CMOT_FLOAT1)])
    for k, n in inputs.items():
        connect(n, "RGBA" if k in ("Dark", "PaleTone", "Light") else "", c, k)
    MEL.connect_material_property(c, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.connect_material_property(c, "Opacity", unreal.MaterialProperty.MP_OPACITY)
    MEL.recompile_material(leaf)
    unreal.EditorAssetLibrary.save_loaded_asset(leaf)


def build_blown_leaves():
    """Blown leaves (docs/wet-world/blown-leaves.md): M_BlownLeaf and M_BlownLeafEarly in /Game/World."""
    build_blown_leaf("M_BlownLeaf", late=True)
    build_blown_leaf("M_BlownLeafEarly", late=False)


def build_lens_distortion():
    """M_LensDistortion: barrel distortion for the action-cam reference preset (a GoPro's wide lens). The image is
    rendered rectilinear at the camera's full field of view; this pulls the middle in so straight lines bow outward
    the way they do in action-cam footage. Round 11: normalised at the frame's corners, not its side edges, so no pixel
    samples outside the rendered frame (the clamp smeared the side edges into streaks); the preset renders wider
    (ReferenceCapture.cpp) so the middle of each side edge still sees 118 deg."""
    mat = new_material("M_LensDistortion")
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
    mat.set_editor_property("blendable_location", unreal.BlendableLocation.BL_SCENE_COLOR_AFTER_TONEMAPPING)
    strength = scalar(mat, "Strength", 0.35, -900, 0)
    code = """
float2 uv = GetViewportUV(Parameters);
float aspect = View.ViewSizeAndInvSize.x * View.ViewSizeAndInvSize.w;
float2 d = (uv - 0.5) * 2.0 * float2(1.0, 1.0 / aspect);
float rc = 1.0 + 1.0 / (aspect * aspect);
float s = (1.0 + K * dot(d, d)) / (1.0 + K * rc);
return 0.5 + d * s * 0.5 * float2(1.0, aspect);
"""
    c = custom(mat, code, ["K"], unreal.CustomMaterialOutputType.CMOT_FLOAT2, -600, 0)
    connect(strength, "", c, "K")
    tex = node(mat, unreal.MaterialExpressionSceneTexture, -300, 0)
    tex.set_editor_property("scene_texture_id", unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0)
    connect(c, "", tex, "UVs")
    MEL.connect_material_property(tex, "Color", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)


# ---------------------------------------------------------------- boats (Visual V2)
BOAT_FOLDER = "/Game/Boats/Materials"

with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Tools", "boats", "gelcoat.hlsl")) as file:
    WATER_RETURN = file.read()
with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Tools", "boats", "pane_finish.hlsl")) as file:
    PANE_FINISH = file.read()


BOAT_CODE = r"""
FinishOut = FilmR;
// Visual V2 boat surfaces: gelcoat (clear coat), antifouling, non-skid, metals, plastic, varnished wood.
// LP: local position (cm, boat frame), WP: world position (cm), N: world normal, LX/LY: world axes of the boat's X/Y.
float3 n = normalize(N);
// Non-skid: moulded ribs anchored to the boat, only where NonSkid > 0. Texture loop (docs/texloop-nonskid): Bean's J/22
// photo measures fine diagonal ribs at 2.3 mm, about 45 degrees to the boat's axis (was an 8 mm diamond). Without the
// detail maps (Medium) this draws them, fading out by 1.8 m before they alias; with them (High, Ultra) the map does.
float nsPh = (LP.x + LP.y) * (6.2831853 / (1.41421356 * 0.228));
float nsFade = (DetailOn > 0.5 ? 0.0f : 1.0f) * (1.0 - saturate((Depth - 60.0) / 120.0));
float3 grad = (LX + LY) * (0.7071068 * 0.35 * sin(nsPh) * NonSkid * nsFade);
// Wet below the splash line: the water level plus the band the waves and heel throw spray to; a ragged, dripping
// edge (streaks along the hull) rather than a ruled line.
float streak = 0.5 + 0.5 * sin(LP.x * 0.21 + sin(LP.x * 0.047) * 3.0);
// (Clipping audit 2: with spray-hull's raised band the ragged edge was 0.4 of it, up to 20 cm of regular teeth every
// 30 cm near the sheer. Now at most 6 cm, half of it a slow 1.1 m noise, and the edge softens as the band grows.)
float wlx = LP.x / 110.0, wli = floor(wlx), wlf = frac(wlx);
wlf = wlf * wlf * (3.0 - 2.0 * wlf);
float wln = lerp(BHASH(float2(wli * 37.13, 7.0)), BHASH(float2((wli + 1.0) * 37.13, 7.0)), wlf);
float wetLine = WaterZ + WetBand * 0.8 + min(WetBand * 0.4, 6.0) * (1.2 * streak + 0.8 * wln - 1.0);
float wetEdge = 3.0 + 0.1 * WetBand;
float wet = 1.0 - smoothstep(wetLine - wetEdge, wetLine + wetEdge, WP.z);
// Deck wetness from rain and spray: up-facing surfaces darken a little, gloss up and carry droplets. Boat fidelity 1: up
// is judged on the side the camera sees (the material is two-sided and generated shells, like the J/22's cockpit sole,
// aren't all wound outward); the shading normal stays the mesh's (the engine flips back faces itself).
float up = saturate(((dot(n, V) < 0.0 ? -n.z : n.z) - 0.4) * 2.5);
// The splash line wets the hull's sides, not the cockpit sole inside it (low cockpits sit near the outside water level).
wet *= 1.0 - up;
float2 cell = floor(LP.xy / 0.9);
float h = BHASH((cell) + float2(12.9898, 78.233));
float2 f = frac(LP.xy / 0.9) - 0.5;
float drop = h > 0.72 ? saturate(1.0 - length(f) * 4.0) : 0.0;
float deckWet = saturate(DeckWet) * up;
grad += (f.x * LX + f.y * LY) * drop * deckWet * 1.2;
float wetAll = saturate(max(wet, deckWet * 0.8));
// Graphics G3: the boat's own livery and wear (BoatLivery.h, from the catalogue): the hull colour and four wear channels,
// per boat (Wear, on the player's and the AI boats' materials) or per instance (the marina's neighbours: custom data 0-3
// wear, 4-6 hull colour; -1 = none).
float4 wear = CD0 >= 0.0 ? float4(CD0, CD1, CD2, CD3) : Wear;
float3 col = (IsHull > 0.5 && CD4 >= 0.0) ? float3(CD4, CD5, CD6) : C.rgb;
float zcm = LP.z;
// Name on the hull (docs/skins, HullName.h): the skin's lettering as cut vinyl on the quarters of every boat but the hero
// J/22 (M_J22HeroSurface has its own). NameTex's red is the letters' cover (white on black, drawn by the pawn); NameRect
// its place in the hull's frame (cm: aft edge X, lower edge Z, length, height), laid by a side-on projection so it follows
// the topsides' curve and reads bow end first on each side (from port the bow is to the left, so U runs aft). Only on
// topsides facing outboard (a catamaran's outer sides) and within NameSpan.y of the centreline (a trimaran's main hull).
// NameColour's alpha 0 (the default, and every boat without a name): nothing. Before the wear, which weathers it.
float nameOut = step(0.0, LP.y * dot(N, LY)) * step(abs(LP.y), NameSpan.y);
float2 nameUV = float2(LP.y < 0.0 ? NameRect.x + NameRect.z - LP.x : LP.x - NameRect.x, NameRect.y + NameRect.w - zcm) / max(NameRect.zw, 1.0);
float nameIn = step(0.0, nameUV.x) * step(nameUV.x, 1.0) * step(0.0, nameUV.y) * step(nameUV.y, 1.0) * step(0.5, IsHull) * nameOut * NameColour.a;
float nameCover = nameIn > 0.0 ? Texture2DSampleLevel(NameTex, NameTexSampler, saturate(nameUV), 0.0).r : 0.0;
col = lerp(col, NameColour.rgb, saturate(nameCover) * nameIn);
float gel = (1.0 - Metal) * saturate(Coat) * (1.0 - saturate(NonSkid)) * (1.0 - Grain);   // texture loop, wood: varnish isn't gelcoat (it chalked)
float rough = R, coat = Coat;
int surf = (int)(Surface + 0.5);
// Carbon shares the orange peel map but has a different porosity, and the J's painted steel has no mould print. Leave its
// finish, the painted spars, glass and all the nonskid independent of GRP.
float grp = (surf == 1 && Porosity >= 0.045) ? gel * (1.0 - SteelHull) : 0.0;
// E1 (docs/environment-1): the rest of the berthed boats' wear seed, per instance (custom data 12-15; -1 = none, as on
// the player's and the AI boats, which keep the look above). Sun 0-1 (a south-west-facing hull bleaches), Wet = metres
// of stain band above the waterline, Site 0 lake / 1 bay / 2 Gulf, Variant (the boat's cover set).
bool seeded = CD12 >= 0.0;
float sunF = seeded ? 0.6 + 0.8 * saturate(CD12) : 1.0;
float salt = seeded ? step(0.5, CD14) : 0.0;
// Variant: one gelcoat batch is never quite another's, plus or minus 3%.
col *= seeded ? 1.0 + gel * 0.03 * (frac(CD15 * 0.618 + 0.31) * 2.0 - 1.0) : 1.0;
// How old and how kept: E1's seeded Age (years) and Care (0 neglected .. 1 tidy): per instance (custom data 10 and 11 on
// the marina's berthed boats, docs/environment-1) or per boat (the Age and Care parameters; Age -1 = unset). Boat fidelity 1:
// ageK (0 new .. 1 worn out) drives every surface's weathering; unset, the livery's oxidation channel stands in.
float age = CD10 >= 0.0 ? CD10 : Age, care = CD10 >= 0.0 ? CD11 : Care;
float ageK = age >= 0.0 ? saturate(age / 20.0) * (1.0 - 0.6 * saturate(care)) : wear.x;
// Texture loop (docs/texture-loop, Bean Nov 8 2026): one number can't tell a few-months boat from a new one, and gave a
// kept 30-year-old hull a half-neglected boat's chalk. Two numbers from the same Age and Care (Tools/texloop/wear.py
// mirrors them): timeK, what the years do and care can't undo (fade, yellowing, dock rash), a quarter of it in the first
// year or two; dirtK, what care removes (chalk, grime, stains), quick in the first months and as heavy as the boat is
// left. Unset (Age -1), both are the livery's oxidation channel, as ageK was. The gelcoat and the grime use them; the
// other surfaces move over as each goes through the loop.
float timeK = age >= 0.0 ? saturate(0.25 * (1.0 - exp(-age / 0.75)) + 0.75 * (1.0 - exp(-age / 18.0))) : wear.x;
float dirtK = age >= 0.0 ? saturate((1.0 - exp(-age)) * (0.15 + 0.85 * (1.0 - saturate(care)))) : wear.x;
// Texture loop, acrylic (docs/texloop-acrylic): the smoked portlights and hatches (kind 15) carry a clear coat for their
// gloss, which made them gelcoat to the chalk, the yellowing and the rust weeps; with an Age they weather by their own lines.
gel *= (age >= 0.0 && abs(Surface - 15.0) < 0.5) ? 0.0f : 1.0f;
// Oxidation: gelcoat chalks under the Texas sun, decks and tops first: paler, flatter, the clear coat gone. Mostly dirt
// (compound and wax take it off), but a kept old hull never polishes back to new.
float ox = saturate(max(wear.x, max(dirtK, 0.3 * timeK)) * sunF) * gel * (0.55 + 0.45 * up);
// Texture loop round 2 (docs/texture-loop): on a hull with an age, chalk comes in blotches (a 40 cm value noise) the way
// a hull oxidises unevenly, not as an even film. (wear.py BLOT; unset boats as before.)
float2 blq = LP.xz / 40.0 + LP.yy / 55.0, blqi = floor(blq), blqf = smoothstep(0.0, 1.0, frac(blq));
float bl00 = BHASH((blqi) + float2(12.99, 78.23)), bl10 = BHASH((blqi + float2(1, 0)) + float2(12.99, 78.23));
float bl01 = BHASH((blqi + float2(0, 1)) + float2(12.99, 78.23)), bl11 = BHASH((blqi + float2(1, 1)) + float2(12.99, 78.23));
ox = age >= 0.0 ? saturate(ox * (0.55 + 0.9 * lerp(lerp(bl00, bl10, blqf.x), lerp(bl01, bl11, blqf.x), blqf.y))) : ox;
float lum = dot(col, float3(0.3, 0.59, 0.11));
// Pale gelcoat goes toward chalk; dark paint (linear polyurethane, slower to chalk) only greys and loses depth.
float3 chalk = lerp(lerp(float3(lum, lum, lum), float3(0.82, 0.80, 0.74), 0.5) * 1.02, col * 1.25 + lum * 0.35 + 0.01, saturate(1.0 - lum * 2.5));
col = lerp(col, chalk, 0.4 * ox);
// White gelcoat yellows with the years in the sun, however well it's kept.
float whiteG = saturate((min(col.r, min(col.g, col.b)) - 0.45) * 4.0);
col *= lerp(float3(1.0, 1.0, 1.0), float3(1.0, 0.965, 0.86), timeK * gel * whiteG * saturate(sunF) * step(0.0, age));   // wear.py YELLOW; unset: as before
rough = lerp(rough, 0.72, ox);
coat *= 1.0 - 0.85 * ox;
// Worn, grimy non-skid: unset Age only (the livery's oxidation channel); with Age the texture loop's lines below do it.
col = lerp(col, col * 0.78 + 0.02, (age >= 0.0 ? 0.0 : wear.x) * saturate(NonSkid) * 0.7);
// Round 12 ("lack of texture on surfaces", "no wear and tear"): three octaves of value noise anchored to the boat (37 cm,
// 9 cm, 2.2 cm) for grime ground into decks and non-skid where feet and water go, and a faint mottle in every gelcoat.
// #405 (Inputs/405-audit on the inputs branch): each octave's lattice is turned (37, 74, 111 deg) and smoothed quintically, so the thresholded
// grime below has no square, stair-stepped edges; WearScale (per class, BoatModelVisuals: 0.7 on the dinghies) sizes it
// to the boat.
float vn = 0.0, amp = 0.6, sc = 37.0 * max(WearScale, 0.05);   // a zero scale would put NaN in every deck
for (int o = 0; o < 3; ++o)
{
    float ang = 0.6458 * (o + 1);
    float2 pr = LP.xy + LP.zz * float2(0.6, -0.4);
    float2 q = float2(dot(pr, float2(cos(ang), -sin(ang))), dot(pr, float2(sin(ang), cos(ang)))) / sc + o * 17.3;
    float2 qi = floor(q), qf = frac(q);
    qf = qf * qf * qf * (qf * (qf * 6.0 - 15.0) + 10.0);
    float a00 = BHASH((qi) + float2(12.99, 78.23)), a10 = BHASH((qi + float2(1, 0)) + float2(12.99, 78.23));
    float a01 = BHASH((qi + float2(0, 1)) + float2(12.99, 78.23)), a11 = BHASH((qi + float2(1, 1)) + float2(12.99, 78.23));
    vn += amp * lerp(lerp(a00, a10, qf.x), lerp(a01, a11, qf.x), qf.y);
    amp *= 0.5;
    sc /= 4.1;
}
vn /= 1.05;
float deckish = up * (1.0 - Metal) * (1.0 - IsHull) * (1.0 - Grain);
// How dirty: from the age and care above, else the livery's oxidation channel.
float dirt = age >= 0.0 ? dirtK : 0.3 + 0.7 * wear.x;     // texture loop: care removes it
float grime = saturate(vn * 1.4 - 0.4) * deckish * dirt * (0.45 + 0.55 * saturate(NonSkid));   // #405: a softer edge (was x1.8)
col = lerp(col, col * 0.76 + float3(0.014, 0.011, 0.007), grime);
rough = lerp(rough, min(rough + 0.18, 0.9), grime);
coat *= 1.0 - 0.6 * grime;
col *= 1.0 + 0.05 * (vn - 0.5) * (1.0 - Metal) * (1.0 - Grain);
// Texture loop, non-skid (docs/texloop-nonskid; Tools/texloop/nonskid/render_levels.py mirrors these lines): the years
// yellow the moulding a little; dirt gathers in grey-tan blotches with a 1.5 cm scuff mottle where feet go, and on
// Medium (no cavity map) as an even dust in the pattern.
float nsK = saturate(NonSkid) * up * (1.0 - Metal);
col *= lerp(float3(1.0, 1.0, 1.0), float3(1.0, 0.975, 0.90), 0.5 * timeK * nsK * step(0.0, age));
float2 sq = LP.xy / 1.5 + float2(11.0, 0.0), sqi = floor(sq), sqf = frac(sq);
sqf = sqf * sqf * (3.0 - 2.0 * sqf);
float sc00 = BHASH((sqi) + float2(12.99, 78.23)), sc10 = BHASH((sqi + float2(1, 0)) + float2(12.99, 78.23));
float sc01 = BHASH((sqi + float2(0, 1)) + float2(12.99, 78.23)), sc11 = BHASH((sqi + float2(1, 1)) + float2(12.99, 78.23));
float nsScuff = saturate((lerp(lerp(sc00, sc10, sqf.x), lerp(sc01, sc11, sqf.x), sqf.y) - 0.5) * 1.6 + 0.5);
float nsBlot = saturate((vn - 0.60 + 0.22 * dirt) * 1.8) * smoothstep(0.2, 0.6, dirt) * (0.35 + 1.3 * nsScuff);   // #405: feathered (was x3.0)
const float3 nsDirt = float3(0.205, 0.198, 0.178);       // grey-tan lake dust and clay (Bean's foredeck photo)
col = lerp(col, nsDirt, saturate((0.3 + 0.45 * dirt) * nsBlot) * nsK);
col = lerp(col, nsDirt, 0.55 * sqrt(saturate(dirt)) * 0.35 * (DetailOn > 0.5 ? 0.0f : 1.0f) * nsK);
rough = lerp(rough, min(rough + 0.1, 0.9), nsBlot * nsK);
// Wood (Grain 1): straight grain along the part's length with slow wander, a varnished tiller's or a weathered toe rail's.
// Frigate: the grain's axis. Her timbers all sit in the ship's frame, so the export paints each one's long axis into the
// mesh's Grain colour attribute (export.py paint_grain: R 0 says it is there, G 0 along the ship, 0.5 athwartships, 1 up);
// a mesh without it (white) keeps the part's X, or up with GrainUp (masts). The figure here and the detail maps' U below
// follow it (gAxis 0 x, 1 z, 2 y: g is LP turned so g.x runs along the timber).
int gAxisVC = (3 - int(step(0.25, VC.g) + step(0.75, VC.g))) % 3;   // G 0 -> 0 (x), 0.5 -> 2 (y), 1 -> 1 (z); no bare-literal conditionals (BoatShaderLiterals)
int gAxis = VC.r < 0.5 ? gAxisVC : int(step(0.5, GrainUp));
float3 g = gAxis == 0 ? LP.xyz : (gAxis == 1 ? LP.zxy : LP.yxz);
float gw = g.y * 0.9 + g.z * 1.3 + 2.5 * sin(g.x * 0.021) + 1.2 * sin(g.x * 0.083 + g.y);
// J-Class 15: a laid deck's planks are quarter-sawn, so their grain runs nearly straight, and each plank has its own (the
// part's wandering figure ran across the seams and, foreshortened along the deck, drew chevrons: the Mac's 1e96e56d helm still).
if (Surface > 17.5)
{
    float gwP = floor((abs(LUV2.y) - LaidA.w) / max(LaidA.x, 1e-3f)) + (LUV2.y > 0.0f ? 50.0f : 0.0f);
    float gwH = BHASH(float2(gwP * 12.9898f + 3.7f, 7.0));
    gw = LP.y * 0.9 + 40.0 * gwH + 0.4 * sin(LP.x * 0.021 + 6.3 * gwH) + 0.15 * sin(LP.x * 0.083 + 3.0 * gwH);
}
else if (abs(Surface - 7.0) < 0.5 && VC.r < 0.5)
{
    // Frigate decks (teak with the Grain attribute): each plank its own near-straight grain, as the laid deck above, by its
    // place across the deck (10 in planks), so one figure doesn't run across the seams and foreshorten into chevrons
    // (the PC's orlop stills at 2fb7bc35: a zigzag moire over the whole floor at 4K).
    float gwP = floor(g.y / 25.4);
    float gwH = BHASH(float2(gwP * 12.9898f + 3.7f, 7.0));
    gw = g.y * 0.9 + 40.0 * gwH + 0.4 * sin(g.x * 0.021 + 6.3 * gwH) + 0.15 * sin(g.x * 0.083 + 3.0 * gwH);
}
else if (VC.r < 0.5)
{
    // Frigate polish: her other timbers (pillars, beams, knees). The small boats' figure has a 6 cm ripple across the part
    // (sin(g.x * 0.083 + g.y)), and at GrainScale 3 its evenly spaced rings ran round a turned pillar as flutes and across a
    // beam's face as sand ripples (the PC's #840 stills, gun-4k-after and berth-90-4k-after); the wander is slow here, along
    // the timber only, and the rings themselves are made uneven below.
    gw = g.y * 0.9 + g.z * 1.3 + 4.0 * sin(g.x * 0.011 + 0.05 * g.z) + 1.5 * sin(g.x * 0.037 + 0.03 * g.y + 2.1);
}
gw /= max(GrainScale, 0.1);   // Frigate: a ship's timbers read from further off, so her figure is coarser (GrainScale 3)
float ring = 0.5 + 0.5 * sin(gw * 6.0 + 4.0 * vn);
float frigWood = 1.0 - step(0.5, VC.r);   // the frigate's timbers (the Grain attribute present)
if (VC.r < 0.5)
{
    // Frigate polish: growth rings as wood has them, not a sine: each year a pale band of earlywood closed by a narrow dark
    // line of latewood, the years unevenly wide (the ring count warped by two octaves of 1D noise, still increasing) and
    // their latewood of uneven weight (a hash per year); docs/frigate-import/ (polish).
    // (vn's finer octaves, 9 and 2 cm, at the small boats' weight rippled the lines across the overhead planks in the PC's
    // #842 close-ups: here they only nudge the rings.)
    float rt = (gw * 6.0 + 1.2 * vn) / 6.2832;
    float rq = rt * 0.31, rqi = floor(rq), rqf = smoothstep(0.0, 1.0, frac(rq));
    float rq2 = rt * 1.7 + 5.0, rqi2 = floor(rq2), rqf2 = smoothstep(0.0, 1.0, frac(rq2));
    rt += 0.9 * (lerp(BHASH(float2(rqi * 12.9898 + 1.3, 7.0)), BHASH(float2((rqi + 1.0) * 12.9898 + 1.3, 7.0)), rqf) - 0.5)
        + 0.35 * (lerp(BHASH(float2(rqi2 * 12.9898 + 1.3, 7.0)), BHASH(float2((rqi2 + 1.0) * 12.9898 + 1.3, 7.0)), rqf2) - 0.5);
    float ryi = floor(rt), ryf = frac(rt);
    float ryH = BHASH(float2(ryi * 78.233 + 1.7, 7.0));
    float late = smoothstep(0.45 + 0.3 * ryH, 0.88, ryf) * (1.0 - smoothstep(0.92, 1.0, ryf));
    ring = 1.0 - late * (0.35 + 0.65 * ryH);
}
// The rings are about a centimetre apart: where a pixel covers more than half a ring they alias into a basket weave (J-Class 15:
// Bluebonnet's whole deck read as woven past a few metres), so they fade to their mean from 0.75 to 2 radians of phase a pixel (gone well before Nyquist's pi).
// (A ray-traced hit or Lumen's card capture has no derivatives and keeps them; wood_port.py's swatches are sharp, so it has no term.)
#if !RAYHITGROUPSHADER && !defined(LUMEN_CARD_CAPTURE)
ring = lerp(ring, 0.5, smoothstep(0.75, 2.0, 6.0 * fwidth(gw)));
#endif
float fleck = saturate(vn * 3.0 - 1.9);
// Texture loop, wood: close up on High the varnish's detail map carries the fine grain, so this broad figure steps back
// there (the grain then measures 3.4 mm across, as ash and sapele do: Tools/texloop/refs/wood.json).
float fig = (DetailOn > 0.5 && abs(Surface - 6.0) < 0.5) ? lerp(1.0, 0.5, 1.0 - saturate((Depth - 150.0) / 450.0)) : 1.0;
// (The frigate's rings are pale most of the way: her bright end stays at the wood's colour and her roughness swings less,
// or the whole timber would brighten and the latewood lines read as grooves.)
col = lerp(col, col * lerp(1.0 - 0.28 * fig, 1.0 + 0.12 * fig * (1.0 - frigWood), ring) * (1.0 - 0.25 * fleck), Grain);
rough = lerp(rough, rough * lerp(lerp(0.85, 1.12, frigWood), lerp(1.25, 1.0, frigWood), ring), Grain);
// Texture loop, waterline (Tools/texloop/waterline/waterline.py, the same table as the hero J/22 bake and the swatches):
// the lake's scum line, slime and bottom film, from Dirt only (care scrubs it off). Measured on TX 7295 EC at Rush Creek:
// a thin ragged grey line about 1.75 cm high, 89% as bright as the gelcoat beside it; a neglected boat's is a 5-8 cm
// tan-brown clay band with olive slime below. Fresh water: no barnacles or mussel crust. Salt water keeps E1's band below.
// Unset Age (player and AI boats): the livery's scum channel stands in. Colours are linear (waterline.py lists them in sRGB).
float wlD = age >= 0.0 ? dirtK : wear.y;
float wlK = (0.4 * pow(max(wlD, 1e-4), 0.3) + 0.3 * smoothstep(0.6, 1.0, wlD)) * step(1e-3, wlD);
float wlClay = smoothstep(0.45, 0.9, wlD);
float wlScale = seeded ? 0.7 + 0.6 * saturate((CD13 - 0.05) / 0.2) : 1.0;   // E1's Wet: how much this berth's water moves
float wlH = (1.0 + 1.6 * wlD + 5.0 * smoothstep(0.55, 1.0, wlD)) * wlScale;
float wlSlimeK = 0.85 * smoothstep(0.4, 0.95, wlD), wlDepth = 4.0 + 16.0 * smoothstep(0.4, 1.0, wlD);
// 1D value noise along the hull: the wash's slow swell (23 cm), the ragged edge (1.5 cm), the run-off streaks (3.5 cm)
float3 wlX = float3(LP.x / 23.0, LP.x / 1.5, (LP.x + 0.3 * zcm) / 3.5);
float3 wlI = floor(wlX), wlF = frac(wlX);
wlF = wlF * wlF * (3.0 - 2.0 * wlF);
float3 wlN = lerp(float3(BHASH(float2((wlI * 12.99 + float3(0.0, 7.1, 14.2)).x, 1.0)), BHASH(float2((wlI * 12.99 + float3(0.0, 7.1, 14.2)).y, 2.0)), BHASH(float2((wlI * 12.99 + float3(0.0, 7.1, 14.2)).z, 3.0))), float3(BHASH(float2(((wlI + 1.0) * 12.99 + float3(0.0, 7.1, 14.2)).x, 1.0)), BHASH(float2(((wlI + 1.0) * 12.99 + float3(0.0, 7.1, 14.2)).y, 2.0)), BHASH(float2(((wlI + 1.0) * 12.99 + float3(0.0, 7.1, 14.2)).z, 3.0))), wlF);
float wlTop = wlH + (0.25 + 0.08 * wlH / wlScale) * (2.0 * (0.6 * wlN.x + 0.4 * wlN.y) - 1.0);
float wlLine = smoothstep(-0.6, -0.1, zcm) * (1.0 - smoothstep(wlTop - 0.2 - 0.06 * wlH, wlTop, zcm));
float wlU = saturate(zcm / max(wlTop, 0.1));
float wlDens = 0.75 + 0.45 * wlClay + 0.35 * smoothstep(0.6, 0.95, wlU);   // a tide mark at the top
wlLine *= clamp(wlDens * (1.0 + (1.0 - 0.85 * wlClay) * (0.6 * (wlN.z - 0.5) + 0.4 * (vn - 0.5))), 0.0, 1.3);   // a dirty band mottles less
float wlFresh = IsHull * (1.0 - salt);
float wlLineK = wlFresh * wlK * wlLine;
col = lerp(col, lerp(float3(0.179, 0.171, 0.147), float3(0.171, 0.119, 0.04), wlClay), wlLineK);
// below the water: a grey-olive film over the bottom paint, and blotches of olive slime hanging from the line
float wlBelow = wlFresh * (1.0 - smoothstep(-1.0, 0.0, zcm));
float wlFilm = wlBelow * 0.45 * wlD * (0.6 + 0.4 * vn);
col = lerp(col, float3(0.171, 0.187, 0.133), wlFilm);
// slime: smeared along the hull by the wash (14 x 3 cm cells), thickest at the line and thinning with depth
float2 wlQ = float2(LP.x / 14.0, zcm / 3.0), wlQi = floor(wlQ), wlQf = smoothstep(0.0, 1.0, frac(wlQ));
float wlBlot = 0.65 * lerp(lerp(BHASH((wlQi) + float2(12.99, 78.23)), BHASH((wlQi + float2(1, 0)) + float2(12.99, 78.23)), wlQf.x),
                           lerp(BHASH((wlQi + float2(0, 1)) + float2(12.99, 78.23)), BHASH((wlQi + float2(1, 1)) + float2(12.99, 78.23)), wlQf.x), wlQf.y) + 0.35 * vn;
float wlDp = saturate(-zcm / wlDepth);
float wlSlime = wlFresh * wlSlimeK * (1.0 - smoothstep(-0.5, 0.2, zcm)) * pow(1.0 - wlDp, 1.5) * smoothstep(0.3 + 0.25 * wlDp, 0.65, wlBlot);
col = lerp(col, float3(0.073, 0.089, 0.025), wlSlime);
float wlCover = saturate(wlLineK + wlSlime + 0.5 * wlFilm);
rough = lerp(rough, 0.8, wlCover);
coat *= 1.0 - 0.7 * wlCover;
// Dock rash and fender marks: soft, sparse smudges in the fender band of the topsides (an ellipse per cell, faded
// edges: hard-edged cells read as camouflage on a big hull).
float2 cs = float2(LP.x / 45.0, zcm / 16.0);
float2 cellS = floor(cs);
float patchS = BHASH((cellS) + float2(41.3, 17.7));
float2 fs = frac(cs) - 0.5;
float smudge = 1.0 - smoothstep(0.12, 0.45, length(fs * float2(1.0, 1.8)));
float scuff = max(wear.z, 0.7 * saturate(4.0 * timeK) * step(0.0, age)) * IsHull *   // dock rash: most of it in the first year of use (texture loop)
    step(abs(n.z), 0.6) * smoothstep(25.0, 40.0, zcm) * (1.0 - smoothstep(70.0, 95.0, zcm)) * step(0.82, patchS) * smudge;
col = lerp(col, col * 0.78 + float3(0.01, 0.01, 0.008), scuff);
// Rust weeps (texture loop, rust lane: Tools/texloop/cards/rust.json, targets in Tools/texloop/refs/rust.json). Plain-steel
// bolts in the hull-deck joint and under deck fittings bleed iron down the topsides: a dark crust at the bolt, then a run
// that pales to a tan stain as the water carries it down (shape from CC0 leak decals: about half a washer wide at the
// head, a third as strong by mid-run). rwN (how many, how long) grows with the years the steel has had; rwA (how strong)
// with how little the boat is cleaned: none on a new or months-old boat, a couple of short ones on a club boat, faint
// ghosts of cleaned stains on a kept classic, many long dark ones on a neglected boat. Unset Age: the livery's rust
// channel drives both, as before, scaled so a club livery (0.3-0.7) reads like a club boat (L2). Salt water makes more.
float rwN = age >= 0.0 ? saturate((age - 1.5) / 12.0) : 0.5 * wear.w;
float rwA = age >= 0.0 ? 1.0 - 0.85 * saturate(care) : 0.8 * wear.w;
rwN = saturate(rwN * (1.0 + 0.5 * salt));
rwA = saturate(rwA * (1.0 + 0.3 * salt));
float rwX = LP.x / 25.0 + LP.y / 61.0;                      // a bolt slot every 25 cm along the hull
float rwI = floor(rwX);
float rwH = BHASH(float2(rwI * 91.7, 7.0)), rwH2 = BHASH(float2(rwI * 23.3 + 1.7, 7.0)), rwH3 = BHASH(float2(rwI * 7.9 + 5.1, 7.0));
float rwOn = step(1.0 - 0.6 * rwN, rwH);                    // at most 6 slots in 10 weep: 2.4 a metre
// Only a weeping slot's side faces pay for the rest (a dynamic branch: whole columns of pixels agree).
[branch] if (rwOn * gel * step(abs(n.z), 0.7) > 0.0)
{
    float rwD = 50.0 + 28.0 * rwH2 - zcm;                       // cm below the bolt
    float rwT = saturate(rwD / ((6.0 + 24.0 * rwN) * (0.6 + 0.8 * rwH3)));
    float rwDx = (frac(rwX) - (0.3 + 0.4 * rwH3)) * 25.0 + 0.5 * sin(zcm * 0.31 + rwI * 2.1) * rwT;
    // Filtered: each mark widens to at least a pixel (1.25e-3 Depth cm) and fades to match, so far boats don't shimmer.
    float rwPx = max(Depth, 1.0) * 8.75e-4;
    float rwW = (0.7 + 0.9 * frac(rwH * 13.1)) * (0.6 - 0.15 * rwT), rwWe = sqrt(rwW * rwW + rwPx * rwPx);
    float rwZq = zcm / 3.0 + rwI * 7.0, rwZi = floor(rwZq), rwZf = smoothstep(0.0, 1.0, frac(rwZq));
    float rwBlot = 0.7 + 0.6 * lerp(BHASH(float2(rwZi * 12.9, 7.0)), BHASH(float2((rwZi + 1.0) * 12.9, 7.0)), rwZf);
    float rwRun = rwBlot * (rwW / rwWe) * exp(-rwDx * rwDx / (rwWe * rwWe)) * exp(-1.2 * rwT) * (1.0 - smoothstep(0.75, 1.0, rwT)) * step(0.0, rwD);
    float rwFdx = rwDx - 0.9 - 0.6 * rwH, rwFw = sqrt(0.0324 + rwPx * rwPx);
    float rwFg = (0.18 / rwFw) * exp(-rwFdx * rwFdx / (rwFw * rwFw)) * smoothstep(0.15, 0.35, rwT) * exp(-3.0 * rwT) * (1.0 - smoothstep(0.6, 0.9, rwT)) * step(0.5, rwH2);
    float rwHr2 = 0.81 + rwPx * rwPx;
    float rwHead = (0.81 / rwHr2) * exp(-(rwDx * rwDx + rwD * rwD) / rwHr2);
    float rwK = saturate(rwA * (1.25 * max(rwRun, 0.6 * rwFg) + 1.6 * rwHead));
    // The crust mottles (0.6 cm value noise); the stain is part dye (multiplies the gelcoat: tan, not grey, where it's thin)
    // and part deposit (covers it), toward rust measured from CC0 scans: Lab 26, 17, 23 at its darkest.
    float2 rwQ = float2(LP.x, zcm) / 0.6, rwQi = floor(rwQ), rwQf = smoothstep(0.0, 1.0, frac(rwQ));
    float rwM = lerp(lerp(BHASH((rwQi) + float2(27.1, 61.7)), BHASH((rwQi + float2(1, 0)) + float2(27.1, 61.7)), rwQf.x),
                     lerp(BHASH((rwQi + float2(0, 1)) + float2(27.1, 61.7)), BHASH((rwQi + float2(1, 1)) + float2(27.1, 61.7)), rwQf.x), rwQf.y);
    float rwV = 0.7 + 0.6 * rwM;
    col = 0.5 * lerp(col, float3(0.11, 0.033, 0.011) * rwV, rwK) + 0.5 * col * pow(float3(0.149, 0.045, 0.017) * rwV, rwK);
    rough = lerp(rough, 0.8, rwK);
    coat *= 1.0 - 0.7 * rwK;
}
// E1: the stain band a berthed hull carries above her waterline (Wet metres), heavier on an old, neglected boat: on salt
// water a tan band with a thin crust of dried salt along its top edge (the lake's is the texture loop's waterline above).
float wetCm = seeded ? max(CD13, 0.0) * 100.0 : 0.0;
float bandTop = wetCm * (0.75 + 0.25 * streak);
float stainBand = IsHull * salt * step(abs(n.z), 0.8) * smoothstep(-2.0, 1.0, zcm) * (1.0 - smoothstep(bandTop - 3.0, bandTop, zcm)) * step(0.5, wetCm);
float stainK = stainBand * (age >= 0.0 ? saturate(1.15 * dirtK) : 0.4) * (0.75 + 0.25 * vn);
col = lerp(col, lerp(float3(0.16, 0.17, 0.08), float3(0.42, 0.36, 0.24), salt), 0.65 * stainK);
float crust = salt * IsHull * stainK * exp(-pow((zcm - bandTop + 1.5) / 1.2, 2.0)) * step(0.5, BHASH(float2(floor(LP.x / 1.5) * 12.7, 7.0)) + 0.3);
col = lerp(col, float3(0.74, 0.73, 0.69), crust);
rough = lerp(rough, 0.8, saturate(stainK + crust));
coat *= 1.0 - 0.7 * saturate(stainK + crust);
// Graphics G8 (round 8: "the boat is not detailed enough/looks flat"): what a real hull carries that a clean one doesn't.
// Black streaks: grey runs washed down the topsides from the toe rail and the stanchion bases by rain, many and faint,
// each its own width and length, strongest just under the sheer and fading toward the waterline.
float sx = LP.x / 6.0 + LP.y / 37.0;
float sh = BHASH(float2(floor(sx) * 57.31, 7.0)), sh2 = BHASH(float2(floor(sx) * 13.7 + 3.0, 7.0));
float sw = exp(-pow((frac(sx) - 0.5) * (age >= 0.0 ? 2.5 + 5.0 * sh2 : 5.0 + 10.0 * sh2), 2.0));   // round 2: wider, softer runs
float sLen = 25.0 + 70.0 * sh;
float sTop = 55.0 + 70.0 * sh2;
float blk = IsHull * step(abs(n.z), 0.75) * step(age >= 0.0 ? 0.85 - 0.5 * dirtK : 0.45, sh) * sw *   // more runs on a dirtier hull
    saturate((zcm - (sTop - sLen)) / sLen) * smoothstep(sTop + 15.0, sTop - 5.0, zcm);
// A clean waxed hull sheds runoff. Keep the darker runs on old finishes
// and break up the regular spacing of the drains on the long topsides.
float retention = age >= 0.0 ? 1.0f : lerp(.11, 1.0, saturate(1.4 * ageK + wear.y));
blk *= lerp(1.0, retention * smoothstep(.22, .58, vn + .15 * sh2), grp);
col = lerp(col, col * float3(0.62, 0.61, 0.58), saturate(blk * (age >= 0.0 ? 1.15 * dirtK : 0.25 + 0.9 * wear.y)));   // a kept hull is washed
// Large, faint tone differences across a hull or deck (gelcoat batches, sun on one side, old repairs): plus or minus 3%.
float2 tp = LP.xz / 160.0;
float2 ti = floor(tp), tf = smoothstep(0.0, 1.0, frac(tp));
float t00 = BHASH((ti) + float2(12.99, 78.23)), t10 = BHASH((ti + float2(1, 0)) + float2(12.99, 78.23));
float t01 = BHASH((ti + float2(0, 1)) + float2(12.99, 78.23)), t11 = BHASH((ti + float2(1, 1)) + float2(12.99, 78.23));
float tone = lerp(lerp(t00, t10, tf.x), lerp(t01, t11, tf.x), tf.y);
col *= 1.0 + gel * 0.06 * (tone - 0.5);
// Fairness: a laid-up hull is never quite flat. Long, shallow undulations (print-through over the bulkheads and the
// core) bend the clear coat's reflections of the sky and the shore the way they wobble along a real hull.
float fair = sin(LP.x * 0.045 + sin(LP.z * 0.031 + LP.x * 0.007) * 2.2) + 0.5 * sin(LP.x * 0.113 + LP.z * 0.05);
// Keep fairing in the mould's frame. Long, shallow waviness bends the reflected
// shoreline along a hull. Crosswise distortion is much smaller on the cap.
float3 axial = LX * (0.018 * fair);
float3 mould = LX * (0.0058 * fair) + cross(LX, LY) * (0.0038 * sin(LP.z*.127 + LP.x*.019 + tone*3.0));
grad += lerp(axial, mould, grp) * gel * (1.0 - up);
float finishDelta = 0.0, haze = 0.0;
// Boat fidelity 1 (docs/boat-fidelity-1): the shared library. Surface is the part's kind (0 none: crew, plastics, glass;
// 1 gelcoat, 2 non-skid, 3 stainless, 4 anodised aluminium, 5 painted aluminium, 6 varnished wood, 7 bare wood, 8 rubber,
// 9 rope, 10 sailcloth, 11 canvas, 12 galvanised or plain steel, 13 black moulded plastic, 14 woven webbing, 15 smoked acrylic,
// 16 sand-cast bronze, 17 three-strand manila (16 and 17 are the J-Class's: their maps are the slot's own TOwnN/TOwnM),
// 18 a laid deck: bare teak (7) drawn as planks, seams, butts, king plank and covering boards from the deck's UVs, below),
// 20 the Veyrholm 69's suede wheel rim, 21 her laid teak (planked from her own layout, hr69.py and hr69_deck.py)): first its weathering with ageK (anchored to the boat by the grime's noise), then,
// close up on High and Ultra (MPC_Boat Detail), a tiling detail map box-projected in the boat's frame (U along the
// part, or up it with GrainUp: masts), fading out between 1.5 and 6 m.
// INSERT_PACKED_ROPE
float woodFail = 0.0;   // texture loop, wood: the varnish's failed share here (the detail map darkens its pores)
float bzVerd = 0.0, bzDark = 0.0, maFuzz = 0.0;   // (ciDirt: the frigate's cast iron, how far rust has got into its pits)
float ciDirt = 0.0;   // J-Class: the bronze's verdigris and its recesses' patina, the manila's hairs (for their detail maps)
// J-Class 15 (docs/jclass-15/): a laid deck (kind 18, MI_Boat_LaidTeak, the LaidDeck switch on). The deck isn't planked in
// the mesh: like her Blender deck (Tools/shipkit/jclass/deck.py planking_terms, ported line for line; keep them in step) the
// pattern comes from three UV maps the export keeps on these faces: UV2 Planking (U along the planks, Ys athwartships, m),
// UV3 Margin (D: square to the sheer in plan; YM: |y| of the covering board's inner edge here, 99 where there is none),
// UV1.y the Aft map's DA (forward of the after edge; UV1.x is the pack entry). Aft's s (how fast the board's edge crosses
// the planks) is YM's slope along U, from the screen derivatives. LaidA (plank pitch, seam, plank length, half the king
// plank), LaidB (covering board, after margin, nib, starboard's butt shift), LaidC (king plank's scarf, covering board's
// scarf, scarf run), LaidD (the after margin's mitre a, b: a D - b DA), LaidE (the butts' stagger over four planks), all in
// metres or plank lengths from deck_bluebonnet.json and her build. It weathers as bare teak (7) underneath.
float ldSeam = 0.0, ldSeen = 0.0, ldTint = 1.0, ldTintK = 0.0, ldAvg = 0.0;
float2 ldOfs = float2(0.0, 0.0);
if (surf == 18)
{
    surf = 7;
    float lU = LUV2.x, lYs = LUV2.y, lD = LUV3.x, lYM = LUV3.y, lDA = PUV.y;
    float lw = LaidA.x, lsw = LaidA.y, lL = LaidA.z, lk = LaidA.w;
    float lcb = LaidB.x, lcba = LaidB.y, lnib = LaidB.z, lshift = LaidB.w;
    float lks = LaidC.x, lcs = LaidC.y, lrun = LaidC.z;
    // A pixel's footprint in metres (aa): the seams' soft edge, and past three seams' widths they fade into the deck's
    // average tone (as the Blender deck's fade_seams); a ray-traced hit or Lumen's card capture takes that average.
    float lSL = 0.0f, laa = 1.0f;
#if !RAYHITGROUPSHADER && !defined(LUMEN_CARD_CAPTURE)
    float2 lgU = float2(ddx(lU), ddy(lU)), lgM = float2(ddx(lYM), ddy(lYM));
    lSL = lYM < 50.0f ? abs(dot(lgM, lgU)) / max(dot(lgU, lgU), 1e-12f) : 0.0f;
    laa = max(0.0012f, 0.75f * length(fwidth(float2(lU, lYs))));
#endif
    #define LD_NEAR(v_, s_) abs((v_) - round((v_) / (s_)) * (s_))
    #define LD_LINE(d_) saturate((0.5f * lsw - (d_)) / laa + 0.5f)
    float lY = abs(lYs);
    float lstb = lYs > 0.0f ? 1.0f : 0.0f;
    float lt = (lYM - lk) / lw, lj = floor(lt), lf = lt - lj;
    float lE = max(lk + lw * (lj + (lf > lnib - 1e-6f ? lf : 0.0f)), lk);
    float lside = lY > lE ? 1.0f : 0.0f;
    float laft = lDA < lcba ? 1.0f : 0.0f;
    float lmargin = max(lside, laft), lnotM = 1.0f - lmargin;
    float lking = (lY < lk ? 1.0f : 0.0f) * lnotM;
    float lplank = lnotM * (1.0f - lking);
    float lnotAft = 1.0f - laft;
    float lmit = lD * LaidD.x - lDA * LaidD.y;          // in the quarters: the covering board's side of the mitre or the margin's
    float lboard = lside * (1.0f - laft * (lmit > 0.0f ? 1.0f : 0.0f));
    float lafter = lmargin - lboard;
    float ljp = floor((lY - lk) / lw);                 // the plank's index out from the king plank, and its butts' offset
    float lmk = ljp - 4.0f * floor(ljp / 4.0f);
    float loff = (lstb * lshift + (lmk < 0.5f ? LaidE.x : lmk < 1.5f ? LaidE.y : lmk < 2.5f ? LaidE.z : LaidE.w)) * lL;
    float sLong = LD_LINE(LD_NEAR(lY - lk, lw)) * max(lplank, lking * (lY > lk - 0.5f * lsw ? 1.0f : 0.0f));
    float sButt = LD_LINE(LD_NEAR(lU - loff, lL)) * lplank;
    float lrk = lrun / (2.0f * lk);
    float lqk = lU - lYs * lrk;
    float sKing = LD_LINE(LD_NEAR(lqk, lks) / sqrt(1.0f + lrk * lrk)) * lking;
    float sEdge = LD_LINE(abs(lY - lE)) * lnotAft;
    float lin = (lY > lk + lj * lw ? 1.0f : 0.0f) * (lY < lk + (lj + lnib) * lw ? 1.0f : 0.0f);
    float sNib = LD_LINE(abs(lf - lnib) * lw / (lSL + 1e-4f)) * lin * lnotAft * (lt > 0.0f ? 1.0f : 0.0f);
    float sAft = LD_LINE(abs(lDA - lcba)) * (1.0f - lside);
    float sMitre = LD_LINE(abs(lmit)) * lside * laft;
    float lrc = lrun / lcb;
    float lq = lU - lD * lrc + lstb * lshift * lcs;
    float sScarf = LD_LINE(LD_NEAR(lq, lcs) / sqrt(1.0f + lrc * lrc)) * lside * lnotAft * (lD < lcb + lnib * lw + 0.005f ? 1.0f : 0.0f);
    #undef LD_LINE
    #undef LD_NEAR
    ldSeam = max(max(max(sLong, sButt), max(sKing, sEdge)), max(max(sNib, sAft), max(sMitre, sScarf)));
    // each piece's own slight tint (the planks by index and length, the boards by length, port and starboard apart),
    // and its own place in the teak detail map, so neighbouring planks don't repeat its grain
    float lseg = floor((lU - loff) / lL);
    float lidx = lplank * ljp - 100.0f * lboard - 300.0f * lafter - 200.0f * lking + 500.0f * lstb * (1.0f - lking);
    float lidy = lplank * lseg + lboard * floor(lq / lcs) + lking * floor(lqk / lks);
    float lh = BHASH((float2(lidx, lidy)) + float2(12.9898f, 78.233f));
    ldTint = 0.9f + 0.2f * lh;
    ldOfs = float2(lh * 3.7f, frac(lh * 7.13f) * 0.5f);
    ldTintK = 1.0f - smoothstep(lw, 3.0f * lw, laa);
    float lfade = 1.0f - smoothstep(lsw, 3.0f * lsw, laa);
    ldSeen = ldSeam * lfade;
    ldAvg = (1.0f - lfade) * lsw / lw;                 // the seams' share of the deck, where they're too fine to draw
}
float metalOut = Metal;    // rust is no metal: what it covers loses its metallic response (texture loop, rust lane)
// Texture loop, rust lane (Tools/texloop/cards/rust.json): rust on the hardware itself. A 0.5 cm value noise (two octaves,
// 1.3 and 0.45 cm) breaks it into patches on parts too small for the grime's noise; the rust is the colour measured from
// CC0 scans (Lab 26-31, 17, 23), matt, with a crusty mottle.
// Projected on the two boat axes across the face (the grime's slanted projection streaks on small upright parts).
float3 hwAn = abs(float3(dot(n, LX), dot(n, LY), dot(n, cross(LX, LY))));
float2 hwP = hwAn.z >= max(hwAn.x, hwAn.y) ? LP.xy : hwAn.y >= hwAn.x ? LP.xz : LP.yz;
float hwPx = length(fwidth(hwP));   // cm a pixel spans across the face (taken here, outside the surface branches)
float2 hwQ = hwP / 1.3;
float hwN = 0.0;
for (int ho = 0; ho < 2; ++ho)
{
    float2 hi = floor(hwQ), hf = smoothstep(0.0, 1.0, frac(hwQ));
    hwN += (ho == 0 ? 0.65f : 0.35f) * lerp(lerp(BHASH((hi) + float2(27.1, 61.7)), BHASH((hi + float2(1, 0)) + float2(27.1, 61.7)), hf.x),
                                          lerp(BHASH((hi + float2(0, 1)) + float2(27.1, 61.7)), BHASH((hi + float2(1, 1)) + float2(27.1, 61.7)), hf.x), hf.y);
    hwQ = float2(hwQ.x * 0.8 - hwQ.y * 0.6, hwQ.x * 0.6 + hwQ.y * 0.8) * 2.9 + 5.3;   // rotated: no lattice blocks
}
float hwMt = abs(frac(hwN * 3.5) * 2.0 - 1.0);   // a continuous mottle (no contour steps): dark crust to orange
float3 hwRust = lerp(float3(0.075, 0.024, 0.010), float3(0.256, 0.071, 0.020), hwMt);
// Metal texture loop (Tools/texloop/cards/metal.json): stainless and anodising read the shared split above. timeK (care
// can't undo it): fine scratches dull the polish, anodising fades to a greyer matt satin. dirtK (care removes it): a
// grey-brown film, tea stain, grime, white oxide powder. metChalk: how much of the pixel is that powder, which is not
// metal (the outputs below give it a diffuse albedo instead of F0).
float metChalk = 0.0;
// One octave of smooth 3D value noise at S cm (round freckles on any face, no hash blocks): 8 corners.
#define MET_VN3(S, K, OUT) { float3 mq = LP / (S), mi = floor(mq), mf = frac(mq); mf = mf * mf * (3.0 - 2.0 * mf); \
    float c000 = BHASH3((mi) + (K)), c100 = BHASH3((mi + float3(1, 0, 0)) + (K)); \
    float c010 = BHASH3((mi + float3(0, 1, 0)) + (K)), c110 = BHASH3((mi + float3(1, 1, 0)) + (K)); \
    float c001 = BHASH3((mi + float3(0, 0, 1)) + (K)), c101 = BHASH3((mi + float3(1, 0, 1)) + (K)); \
    float c011 = BHASH3((mi + float3(0, 1, 1)) + (K)), c111 = BHASH3((mi + float3(1, 1, 1)) + (K)); \
    OUT = lerp(lerp(lerp(c000, c100, mf.x), lerp(c010, c110, mf.x), mf.y), lerp(lerp(c001, c101, mf.x), lerp(c011, c111, mf.x), mf.y), mf.z); }
// Surface 21 is the laid deck on the Veyrholm. Metres in the hull frame,
// also used by the individual Gallery parts. Layout from hr69.py and hr69_deck.py.
float teakCavity = 0.0;
[branch] if (surf == 21)
{
    float2 pos = LP.xy * .01;
    float x = pos.x, y = abs(pos.y);
    float2 grain = pos;
    float pitch = .085;
    float seed = 0.0;
    float3 across = LY;
    float board = 0.0;
    // The sheer and half breadth follow the parabolas in the hull stations.
    // Subtract the breadth lost forward of the first sprung plank.
    float dx = x + 4.0;
    float curve = x < -4.0 ? .0070408f : .01413265f;
    float breadth = 2.945 - dx*dx*curve;
    float sheer = 1.84357 + dx*dx*.00163265;
    float sweep = max(0.0, dx*dx - 9.97*9.97) * .01413265;
    float slope = 2.0 * dx * curve;
    float2 lid = float2(0,0), ext = float2(0,0);
    if (abs(x - 7.056) < .570 && y < .6755)
    {
        lid = float2(x - 7.056, pos.y);
        ext = float2(.57,.6755);
    }
    else if (abs(x + 9.38) < .720 && abs(y - .810) < .731)
    {
        lid = float2(x + 9.38, y - .810);
        ext = float2(.720,.731);
    }
    else if (abs(x + 9.35) < .6995 && abs(y - 2.002) < .3515)
    {
        lid = float2(x + 9.35, y - 2.002);
        ext = float2(.6995,.3515);
    }
    if (ext.x > 0.0)
    {
        // Two mitred borders around each straight-planked lid.
        float2 edge = ext - abs(lid);
        seed = x > 0.0 ? 73.0f : 94.0 + sign(pos.y)*11.0;
        grain = lid;
        board = sign(lid.y) * floor(abs(lid.y) / pitch);
        across *= x < 0.0 ? sign(pos.y) : 1.0f;
        if (min(edge.x,edge.y) < .100)
        {
            seed += step(.05,min(edge.x,edge.y)) * 9.0;
            board = 17.0 * sign(lid.y);
            if (edge.x < edge.y)
            {
                grain = lid.yx;
                board = 21.0 * sign(lid.x);
                across = LX;
            }
        }
    }
    else if (x < -10.83 && LP.z < 60.0)
    {
        pitch = .078;
        board = floor(pos.y / pitch);
        seed = 63.0;
        // The tapered inlay has a continuous 60 mm perimeter. The grip
        // over the ladder cassette is a separate transverse piece.
        float end = min(x + 11.887, -10.857 - x - .515*max(y-1.248,0.0));
        bool grip = abs(x+11.644) < .106 && y < .268 && LP.z > 45.0;
        if (grip || min(end,1.695-y) < .062)
        {
            board = 0.0;
            seed = grip ? 41.0f : 27.0f;
            if (grip || end < 1.695-y)
            {
                grain = pos.yx;
                across = LX;
            }
        }
    }
    else if (x < -10.76 && LP.z > 188.0)
    {
        grain = pos.yx;
        across = LX;
        seed = 54.0;
    }
    else if (x < 10.0 && abs(y-breadth+.041) < .065 && LP.z > 100.0*sheer+.15)
    {
        // Long cap on the toe rail, independent of the boards underneath.
        grain.y = y-breadth;
        seed = sign(pos.y)*37.0;
        across = normalize(sign(pos.y)*LY + slope*LX);
    }
    else if (x < 10.0 && y > .054)
    {
        grain.y += sign(pos.y) * sweep;
        board = sign(pos.y)*floor(abs(grain.y) / pitch);
        if (sweep > 0.) across = normalize(LY + sign(pos.y) * slope * LX);
    }
    // Run a different length of timber down each plank. Preserve broad
    // colour differences beyond the distance at which fibres disappear.
    float3 pick = frac((seed + board + 1.0) * float3(.618034,.414214,.754878));
    pick = frac((pick + pick.yzx) * (pick.zxy + 17.31));
    float plankTone = pick.x - .5;
    col *= float3(1.04,1.035,.99) + plankTone * float3(.22,.27,.34);
    col = lerp(col, float3(.345,.327,.286), .74 * ageK);
    rough = lerp(R + .066 * plankTone, .84, ageK);
    float detail = 1.0 - smoothstep(190., 870., Depth);
    if (DetailOn > .5 && detail > 0.)
    {
        float2 st = grain / float2(1.6,.48);
        st.x *= .86 + .33 * pick.y;
        st.y += .006*sin(2.3*grain.x + pick.z*13.) + .002*sin(7.4*grain.x + board);
        float3 wood = Texture2DSample(TTeakM, View.MaterialTextureBilinearWrapedSampler, st + pick.yz).rgb;
        float figure = wood.r - .50;
        teakCavity = wood.g * detail;
        col *= 1.0 + detail * (figure * float3(.74,.87,1.02) - wood.g * .17);
        rough = saturate(rough + detail * (.15 * wood.g - .14 * figure));
        grad += (across - n * dot(across,n)) * ((wood.b - .5) * .28 * detail);
    }
    // Rain brings out the warmer heartwood under the surface film.
    col *= lerp(float3(1,1,1),float3(.98,.85,.72),wetAll);
}
else if (surf == 3)          // 316 stainless: polished new (R x 0.47), dulled by fine scratches with time and a grey-brown film with dirt;
{                       // tea-staining: golden-brown translucent freckles, then patches (lake L2 ~2% of the area, L4 ~13%; a kept L3 none)
    float teaK = dirtK * (0.45 + 0.55 * salt);
    float tz1 = 0.0, tz2 = 0.0;
    MET_VN3(0.25, float3(41.3, 17.7, 37.1), tz1);
    MET_VN3(0.11, float3(19.1, 53.3, 37.1), tz2);
    float tz = 0.65 * tz1 + 0.35 * tz2;
    float freckThr = 0.786 - 0.45 * teaK, teaThr = 0.851 - 0.49 * teaK;
    float freck = smoothstep(freckThr, freckThr + 0.16, tz) * smoothstep(0.48, 0.62, vn) * smoothstep(0.12, 0.22, teaK);
    float tea = max(freck, smoothstep(teaThr, teaThr + 0.03, vn) * saturate(tz * 1.8 - 0.25)) * (0.5 + 0.5 * saturate(teaK * 2.5));
    rough = lerp(max(.105, rough * .47), rough * 1.3, timeK) + .15 * dirtK;
    col = lerp(col, col * float3(0.92, 0.89, 0.84), 0.8 * dirtK);
    col = lerp(col, col * float3(0.84, 0.64, 0.44), 0.85 * tea);   // a translucent film: the metal shows through
    rough = lerp(rough, 0.5, tea);
}
else if (surf == 4)     // clear anodising: time fades it to a greyer, matt satin; dirt brings a grime film and white oxide powder,
{                       // scattered spots first, then mottled patches (lake L2 ~1% of the area, L4 ~7%, kept L3 none; salt more)
    float lumA = dot(col, float3(0.3, 0.59, 0.11));
    col = lerp(col, float3(lumA, lumA, lumA) * 0.85, 0.6 * timeK);
    rough = lerp(rough, 0.55, timeK * (0.7 + 0.3 * vn));
    float grimeA = 0.8 * dirtK * saturate(vn * 2.5 - 0.8);
    col *= (1.0 - 0.25 * grimeA) * lerp(float3(1.0, 1.0, 1.0), float3(1.0, 0.98, 0.95), grimeA);
    rough += 0.08 * dirtK;
    float oxK = dirtK * (0.4 + 0.6 * salt);
    float oz = 0.0;
    MET_VN3(0.3, float3(27.1, 61.7, 37.1), oz);
    float oxThr = 0.807 - 0.40 * oxK, spotThr = 0.96 - 0.30 * oxK;
    float spots = smoothstep(spotThr, spotThr + 0.04, oz) * smoothstep(0.45, 0.60, vn) * smoothstep(0.10, 0.18, oxK);
    float oxA = max(spots, smoothstep(oxThr, oxThr + 0.04, vn) * saturate(oz * 2.2 - 0.7));
    col = lerp(col, float3(0.80, 0.80, 0.78), 0.85 * oxA);
    rough = saturate(lerp(rough, 0.9, oxA));
    metChalk = 0.9 * oxA;
}
#undef MET_VN3
else if (surf == 5)     // painted aluminium: the paint chalks (as dark gelcoat does, above) and chips to grey metal
{
    // Chips are small, sparse flakes (mast close-up, Nov 2026: one hashed 1.3 cm cell per chip drew square, stair-stepped
    // blocks on a berthed neighbour's white mast a few centimetres from the lens; the rust lane's 1.3 cm noise then read as
    // camouflage that close). Two octaves of rotated value noise at 0.5 and 0.17 cm across the face (hwP), cut at a narrow
    // band: 3% of the paint at ageK 0.2, 5% at 0.5, 10% at 1 (numpy port, docs/mast-closeup). Past a metre or two a flake is
    // under a pixel, so the term fades to its mean cover by 3 m and stays put instead of shimmering.
    float2 cpQ = hwP / 0.5 + 3.7;
    float cpN = 0.0;
    for (int cpO = 0; cpO < 2; ++cpO)
    {
        float2 cpI = floor(cpQ), cpF = smoothstep(0.0, 1.0, frac(cpQ));
        cpN += (cpO == 0 ? 0.65f : 0.35f) * lerp(lerp(BHASH((cpI) + float2(27.1, 61.7)), BHASH((cpI + float2(1, 0)) + float2(27.1, 61.7)), cpF.x),
                                              lerp(BHASH((cpI + float2(0, 1)) + float2(27.1, 61.7)), BHASH((cpI + float2(1, 1)) + float2(27.1, 61.7)), cpF.x), cpF.y);
        cpQ = float2(cpQ.x * 0.8 - cpQ.y * 0.6, cpQ.x * 0.6 + cpQ.y * 0.8) * 2.9 + 5.3;
    }
    float chipT = 0.80 - 0.10 * ageK;
    // The cut widens to the noise's change across a pixel (about 3.4 a cm), so flake edges stay soft where they near a pixel.
    float cpW = max(0.01, 1.7 * hwPx);
    float chipNear = lerp(smoothstep(chipT + 0.01 - cpW, chipT + 0.01 + cpW, cpN), 0.01 + 0.085 * ageK, smoothstep(100.0, 300.0, Depth));
    float chip = ageK * chipNear * saturate(vn * 2.0 - 0.5);
    col = lerp(col, float3(0.42, 0.43, 0.44), chip);
    rough = lerp(rough, 0.45, chip);
    coat *= 1.0 - chip;
}
else if (surf == 6 || surf == 7)
{
    // Texture loop, wood (Tools/texloop/cards/wood.json, scored by Tools/texloop/wood/score_wood.py; wood_port.py mirrors this
    // block line for line, keep them in step): Time (timeK: the wood darkens, varnish ambers, teak silvers) and Dirt (dirtK:
    // failed varnish, water stains, mildew). A kept older boat (Care 0.5-0.9 and up, three years on) is revarnished and oiled.
    float wCare = age >= 0.0 ? saturate(care) : 0.5, wAge = age >= 0.0 ? age : 6.0;
    float keptK = smoothstep(0.5, 0.9, wCare) * saturate(wAge / 3.0);
    // A field of patches stretched along the grain: vn's three octaves at 2.5x across the part.
    float pn = 0.0, pa = 0.6, ps = 37.0;
    for (int po = 0; po < 3; ++po)
    {
        float2 q = (float2(LP.x, LP.y * 2.5) + LP.zz * float2(0.6, -0.4)) / ps + po * 17.3;
        float2 qi = floor(q), qf = frac(q);
        qf = qf * qf * (3.0 - 2.0 * qf);
        float b00 = BHASH((qi) + float2(12.99, 78.23)), b10 = BHASH((qi + float2(1, 0)) + float2(12.99, 78.23));
        float b01 = BHASH((qi + float2(0, 1)) + float2(12.99, 78.23)), b11 = BHASH((qi + float2(1, 1)) + float2(12.99, 78.23));
        pn += pa * lerp(lerp(b00, b10, qf.x), lerp(b01, b11, qf.x), qf.y);
        pa *= 0.5;
        ps /= 4.1;
    }
    pn /= 1.05;
    // one octave of value noise on a unit grid (wood_port.fine_noise): rounded blobs, not square cells
    #define WOOD_VN(q_, out_) { float2 wq_ = (q_), wi_ = floor(wq_), wf_ = frac(wq_); wf_ = wf_ * wf_ * (3.0 - 2.0 * wf_); \
        out_ = lerp(lerp(BHASH((wi_ + float2(3.1, 0)) + float2(12.99, 78.23)), BHASH((wi_ + float2(4.1, 0)) + float2(12.99, 78.23)), wf_.x), \
                    lerp(BHASH((wi_ + float2(3.1, 1)) + float2(12.99, 78.23)), BHASH((wi_ + float2(4.1, 1)) + float2(12.99, 78.23)), wf_.x), wf_.y); }
    if (surf == 6)      // varnish: the wood darkens and the film ambers with Time; it satins unless revarnished; with Dirt it hazes, then fails
    {
        col *= lerp(float3(1.0, 1.0, 1.0), float3(0.68, 0.56, 0.48), timeK * timeK);   // slow at first: decades, not years
        float satin = saturate(timeK * 6.0) * (1.0 - keptK);
        col *= lerp(float3(1.0, 1.0, 1.0), float3(1.03, 0.97, 0.84), 0.6 * timeK);
        col *= lerp(1.0, lerp(0.84, 1.05, ring), timeK);   // the latewood darkens with the years: an old part's grain stands out
        // dings: dents and scrapes along the grain, filled and recoated, gather with Time (an irregular dot in some 40 x 4 mm cells)
        float2 wdq = float2(LP.x / 4.0, LP.y / 0.4), wdi = floor(wdq);
        float sh0 = BHASH((wdi + float2(9.7, 1.3)) + float2(12.99, 78.23));
        float2 so = float2(BHASH((wdi + float2(2.2, 5.5)) + float2(12.99, 78.23)), BHASH((wdi + float2(7.4, 0.6)) + float2(12.99, 78.23))) - 0.5;
        float sr = 0.12 + 0.18 * BHASH((wdi + float2(0.3, 8.8)) + float2(12.99, 78.23));
        float wob;
        WOOD_VN(wdq * 4.0, wob);
        float sd = length((wdq - wdi - 0.5 - 0.5 * so) * float2(1.0, 1.4)) * (0.8 + 0.4 * wob);
        float dings = (1.0 - smoothstep(sr * 0.7, sr, sd)) * step(1.0 - 0.4 * saturate(timeK * 1.5 - 0.3), sh0);
        col = lerp(col, col * 0.5, 0.65 * dings);
        float cover = 1.4 * pow(saturate(dirtK - 0.24), 2.0);      // the share of the surface whose film has failed
        // the failure's outline: the patches, the soft early wood, and a 4 mm noise that makes the edge flake
        float fl;
        WOOD_VN(float2(LP.x / 0.5, LP.y / 0.35), fl);
        float fv = pn * 0.75 + 0.25 * (1.0 - ring) + 0.06 * (fl - 0.5);
        float thr = 0.725 - 0.62 * cover + 0.14 * cover * cover;  // fv's quantile at 1 - cover (measured on a 1 m face)
        float fw = 0.05 + 0.10 * (1.0 - saturate((dirtK - 0.24) * 2.0));   // a soft worn-through edge early, a torn one late
        float wFail = cover > 0.001 ? smoothstep(thr - fw, thr + fw, fv) : 0.0;
        // worn through on a used boat the wood bleaches to a pale grey-tan; only neglect turns it dark grey
        float3 bare = lerp(col * 0.45 + float3(0.24, 0.21, 0.17) * 0.55, float3(0.125, 0.105, 0.08), saturate((dirtK - 0.5) * 2.5));
        float stainE = saturate(1.0 - abs(fv - thr) * 9.0) * saturate((dirtK - 0.5) * 2.5);   // black water stains at the torn edge
        bare = lerp(bare, float3(0.035, 0.03, 0.025), 0.55 * stainE * saturate(0.6 + 0.4 * ring));
        float lift = smoothstep(thr - 0.07, thr - 0.03, fv) * (1.0 - wFail) * saturate((dirtK - 0.6) * 2.5);   // the lifted film frosts
        col = lerp(col, col * 0.75 + 0.06, 0.2 * lift);
        // round the wear the film dulls first: a soft hazy halo, flatter and greyer, before it goes through
        float dull = smoothstep(thr - 0.22, thr, fv) * (1.0 - wFail) * saturate((dirtK - 0.3) * 3.0);
        float lumD = dot(col, float3(0.3, 0.59, 0.11));
        col = lerp(col, float3(lumD, lumD, lumD) * 1.1, 0.5 * dull);
        // what film is left on a neglected boat has gone dark amber and crazed
        float oldK = saturate((dirtK - 0.6) * 2.5);
        col *= lerp(float3(1.0, 1.0, 1.0), float3(0.62, 0.50, 0.34), oldK);
        float crz;
        WOOD_VN(float2(LP.x / 0.6, LP.y / 0.6), crz);
        col = lerp(col, col * 0.4, 0.6 * (1.0 - smoothstep(0.0, 0.035, abs(crz - 0.5))) * oldK);
        col = lerp(col, bare, wFail);
        woodFail = wFail;
        float hazeK = saturate((dirtK - 0.2) * 2.0);
        float lumV = dot(col, float3(0.3, 0.59, 0.11));
        col = lerp(col, float3(lumV, lumV, lumV) * 1.18, 0.35 * hazeK);   // the film hazes: scratches, dried spray
        rough = lerp(lerp(lerp(lerp(rough, 0.45, 0.8 * satin), 0.36, hazeK), 0.55, dull), 0.78, wFail);
        coat *= (1.0 - 0.25 * satin) * (1.0 - 0.2 * hazeK) * (1.0 - 0.6 * dull) * (1.0 - 0.6 * oldK) * (1.0 - wFail);
    }
    else                // bare teak: silvers in the sun within the first year unless an owner oils it; neglect brings mildew
    {
        float silver = saturate(timeK * 3.0) * (1.0 - keptK);
        float lumT = dot(col, float3(0.3, 0.59, 0.11));
        float sv = 0.95 * silver * (0.72 + 0.28 * saturate(pn * 2.0 - 0.3));    // patchy: hands keep some of it browner
        col = lerp(col, float3(0.215, 0.205, 0.19) * sqrt(lumT / 0.2), sv);
        float tsk;   // weathered teak is streaky along the grain, warm brown in the open early wood
        WOOD_VN(float2(LP.x / 8.0, LP.y / 0.35), tsk);
        col *= lerp(1.0, lerp(0.70, 1.15, tsk) * lerp(1.10, 0.86, ring), sv);
        col = lerp(col, col * float3(1.12, 0.98, 0.82), 0.4 * sv * (1.0 - ring));
        float oil = keptK * (1.0 - silver);
        col *= lerp(1.0, 0.70, oil);
        float mil = saturate((dirtK - 0.45) * 2.0) * (0.68 + 0.2 * pn + 0.12 * (1.0 - ring));   // streaky along the grain
        col = lerp(col, float3(0.055, 0.052, 0.046), 0.95 * mil);
        // mildew: dark streaks along the grain, diffuse at the ends, more of them the dirtier it is
        float ms1, ms2;
        WOOD_VN(float2(LP.x / 5.0, LP.y / 0.25), ms1);
        WOOD_VN(float2(LP.x / 1.2, LP.y / 1.2), ms2);
        float ms = smoothstep(0.45, 0.8, ms1) * (0.4 + 0.6 * ms2);
        col = lerp(col, float3(0.022, 0.0208, 0.0184), 0.9 * ms * saturate((dirtK - 0.6) * 3.0));
        rough = lerp(rough, 0.86, saturate(silver + 0.5 * dirtK)) - 0.12 * oil;
        coat = 0.0;
    }
    #undef WOOD_VN
}
else if (surf == 8 && age < 0.0)     // rubber and soft PVC, Age unset: as before (with an age, RUBBER_WEAR below)
{
    col = lerp(col, col + 0.05, ageK);
    rough = lerp(rough, 0.85, ageK);
}
else if (surf == 9)     // rope (texture loop, docs/texture-loop/rope.md; as M_RigRope): timeK and dirtK at the rope's own
{                       // age (kept boats replace their lines): sun fade, grime in the weave, mildew and a grey-green film
    float cr = saturate(care);
    float ra = age >= 0.0 ? min(age, 3.0 + 12.0 * (1.0 - cr)) : 0.0;
    float rT = age >= 0.0 ? saturate(0.25 * (1.0 - exp(-ra / 0.75)) + 0.75 * (1.0 - exp(-ra / 18.0))) : timeK;
    float rD = age >= 0.0 ? saturate((1.0 - exp(-ra)) * (0.15 + 0.85 * (1.0 - cr))) : dirtK;
    float lumR = dot(col, float3(0.2126, 0.7152, 0.0722));
    col = lerp(col, saturate(lumR * 0.75 + 0.12) * float3(1.0, 0.985, 0.94), 0.55 * saturate(0.35 * rT + 0.1 * rD));
    col = lerp(col, col * float3(0.52, 0.50, 0.45) + float3(0.012, 0.011, 0.008), saturate(0.8 * rD * (0.75 + 0.5 * vn)));
    rough = lerp(rough, 0.85, saturate(0.45 * rT + 0.75 * rD) * 0.4);
    float milK = max((rD - 0.6) / 0.4, 0.0) * (1.0 - cr);
    float milCell = BHASH((floor(LP.xz / 0.6)) + float2(19.3, 47.9));
    col = lerp(col, float3(0.035, 0.040, 0.028), 0.6 * milK * step(0.9, milCell) * saturate(vn * 2.5 - 1.0));
    col = lerp(col, float3(0.19, 0.20, 0.16), 0.45 * milK);
}
else if (surf == 12)    // galvanised or plain steel (anchor, keel bolts and nuts; trailers and chain in the world)
{
    // Rust lane: the zinc's spangle dulls to grey within a few years, kept or not; on a left boat it blooms white; then
    // it wears through to red rust, in pits and edges first, spreading in patches (coverage stands in for the CC0
    // rusty-steel scans, Metal020-026: about 1% on a club boat, 2-3% on a kept classic, a quarter on a neglected boat).
    float stDull = age >= 0.0 ? saturate(age / 3.0) : 1.0f;
    float stK = age >= 0.0 ? saturate((age - 1.0) / 12.0) * (1.0 - 0.7 * saturate(care)) : ageK;
    // a fine octave (0.5 cm, rotated lattice) mottles the zinc and rags the rust's edges
    float2 fq = float2(hwP.x * 0.8 - hwP.y * 0.6, hwP.x * 0.6 + hwP.y * 0.8) / 0.5, fi = floor(fq), ff = smoothstep(0.0, 1.0, frac(fq));
    float hwF = lerp(lerp(BHASH((fi) + float2(41.3, 17.7)), BHASH((fi + float2(1, 0)) + float2(41.3, 17.7)), ff.x),
                     lerp(BHASH((fi + float2(0, 1)) + float2(41.3, 17.7)), BHASH((fi + float2(1, 1)) + float2(41.3, 17.7)), ff.x), ff.y);
    col = lerp(col, float3(0.30, 0.31, 0.31), 0.6 * stDull);
    col *= 0.93 + 0.14 * (0.6 * hwN + 0.4 * hwF);      // zinc's tonal mottle
    rough = lerp(rough, 0.6, stDull);
    float bloom = stDull * (1.0 - saturate(care)) * saturate(hwN * 3.0 - 1.6);
    col = lerp(col, float3(0.55, 0.55, 0.53), 0.6 * bloom);
    metalOut *= 1.0 - 0.8 * bloom;
    float stT = 1.0 - 0.286 * stK, stF = hwN + 0.25 * vn + 0.12 * (hwF - 0.5), stOn = step(0.02, stK);
    float stRust = smoothstep(stT, stT + 0.10, stF) * stOn;
    float stHalo = smoothstep(stT - 0.09, stT, stF) * (1.0 - stRust) * stOn;     // a brown bleed round each patch
    col = lerp(col, float3(0.24, 0.12, 0.05), 0.45 * stHalo);
    // orange at a patch's edges, a dark crust at its heart (no dark rim)
    col = lerp(col, lerp(float3(0.075, 0.024, 0.010), float3(0.256, 0.071, 0.020), saturate(1.3 - (stF - stT) / 0.18) * (0.4 + 0.6 * hwF)), stRust);
    float stFleck = smoothstep(0.72, 0.80, hwF) * smoothstep(stT - 0.16, stT - 0.04, stF) * (1.0 - stRust) * stOn;   // flecks round each patch
    // round 5: a 1.8 mm grain in the zinc and pin-head rust specks ahead of each patch, faded out by 3 m (no shimmer)
    float2 sq = float2(hwP.x * 0.6 - hwP.y * 0.8, hwP.x * 0.8 + hwP.y * 0.6) / 0.18, si = floor(sq), sf = smoothstep(0.0, 1.0, frac(sq));
    float stSp = lerp(lerp(BHASH((si) + float2(63.7, 11.9)), BHASH((si + float2(1, 0)) + float2(63.7, 11.9)), sf.x),
                      lerp(BHASH((si + float2(0, 1)) + float2(63.7, 11.9)), BHASH((si + float2(1, 1)) + float2(63.7, 11.9)), sf.x), sf.y);
    float stNear = 1.0 - smoothstep(100.0, 300.0, Depth);
    stSp = lerp(0.5, stSp, stNear);
    col *= 0.95 + 0.10 * stSp;
    float stSpk = smoothstep(0.80, 0.86, stSp) * smoothstep(stT - 0.30, stT - 0.05, stF) * (1.0 - stRust) * stOn * stNear;
    stFleck = max(stFleck, stSpk);
    col = lerp(col, float3(0.20, 0.065, 0.020), 0.8 * stFleck);
    rough = lerp(rough, 0.85, max(stRust, 0.5 * stHalo));
    metalOut *= saturate(1.0 - stRust - 0.4 * stHalo - 0.8 * stFleck);
    coat *= 1.0 - stRust;
}
else if (surf == 16)    // J-Class 15: sand-cast bronze (Bluebonnet's winches, blocks, cleats, portlights, binnacle; her slice 11 card,
{                       // Tools/shipkit/jclass/weathering.py bronze). New it is a golden metal; the years brown its open faces to a
                        // patina (a kept yacht's are polished bright again), the recesses keep theirs and darken (bzDark, drawn in
                        // the detail map's pits close up), and verdigris gathers where water stands and dries, salt water's more.
                        // Age unset: time is the livery's oxidation channel, the verdigris its fittings channel (the catalogue).
    float bzT = saturate(timeK * 2.5);
    float bzKept = 0.85 * saturate(care) * (age >= 0.0 ? saturate(age / 3.0) : 1.0f);   // a kept yacht's bronze is polished
    float bzOpen = bzT * (1.0 - bzKept) * (0.7 + 0.3 * saturate(vn * 2.0 - 0.4));       // blotchy over a fitting
    float3 bzPat = lerp(float3(0.117, 0.054, 0.021), float3(0.034, 0.021, 0.012), saturate(bzT * (0.3 + 0.8 * vn)));   // brown, then dark
    col = lerp(col, bzPat, bzOpen);
    metalOut = lerp(metalOut, 0.7, bzOpen);
    rough = lerp(rough, 0.62, 0.8 * bzOpen);
    bzDark = saturate(timeK + dirtK);
    bzVerd = age >= 0.0 ? smoothstep(0.5, 0.9, dirtK) * (0.4 + 0.6 * salt) : saturate(2.0 * wear.w);
    // past the detail map's reach the verdigris is a thin soft bloom on the open faces, thicker in the grime noise's lows
    float bzBloom = bzVerd * 0.12 * saturate(1.4 - vn);
    col = lerp(col, float3(0.117, 0.305, 0.216), bzBloom);
    metalOut *= 1.0 - bzBloom;
    rough = lerp(rough, 0.9, bzBloom);
}
else if (surf == 19)    // Frigate polish: cast iron, blacked (her guns, the carriages' ironwork, the galley stove; import_frigate.py). The
{                       // blacking (lamp black in oil) is a satin near-black over a sand-cast skin that undulates a few centimetres
                        // across; handling and the years wear it thin on the highs to a dark grey sheen of the metal, and rust browns
                        // the lows in soft patches. Close up the slot's own maps (the cast bronze's sand pits, OwnDetailN/M) hold
                        // rust in the pits (below). Age unset: time and dirt are the livery's oxidation channel, as everywhere.
    float2 ciQ = hwP / 4.0 + 2.3, ciI = floor(ciQ), ciF = smoothstep(0.0, 1.0, frac(ciQ));
    float ciN = lerp(lerp(BHASH((ciI) + float2(31.7, 57.1)), BHASH((ciI + float2(1, 0)) + float2(31.7, 57.1)), ciF.x),
                     lerp(BHASH((ciI + float2(0, 1)) + float2(31.7, 57.1)), BHASH((ciI + float2(1, 1)) + float2(31.7, 57.1)), ciF.x), ciF.y);
    ciN = lerp(ciN, 0.5, smoothstep(0.6, 1.5, 0.25 * hwPx));      // past a few metres the skin's mottle fades to its mean
    rough = saturate(rough * (0.85 + 0.3 * ciN));                 // satin and matt by turns: the cast skin read from a few metres
    float ciWorn = saturate(timeK * 1.5) * (1.0 - 0.6 * saturate(care)) * saturate(ciN * 1.8 - 0.6) * (0.6 + 0.4 * vn);
    col = lerp(col, float3(0.085, 0.082, 0.078), 0.6 * ciWorn);   // the blacking thin on the highs: dark grey iron
    metalOut = lerp(metalOut, 0.65, ciWorn);
    rough = lerp(rough, 0.42, 0.5 * ciWorn);
    // (The PC's #842 close-ups: with the 37 cm grime noise shaping it the rust drew orange camouflage blotches over a barrel;
    // a navy gun is kept blacked, so the rust is the 4 cm skin's lows only, faint, its amount varied by the grime noise.)
    float ciRust = saturate(dirtK * 1.2) * smoothstep(0.32, 0.16, ciN) * (0.4 + 0.6 * vn);
    col = lerp(col, float3(0.10, 0.048, 0.024), 0.3 * ciRust);   // in the lows, a dull brown
    metalOut *= 1.0 - 0.5 * ciRust;
    rough = lerp(rough, 0.8, 0.5 * ciRust);
    ciDirt = saturate(0.25 + dirtK);
}
else if (surf == 17)    // J-Class 15: three-strand manila (Bluebonnet's sheets, guys, tails and coils; weathering.py manila). New,
{                       // straw-gold with a little sheen; the sun and the years grey it, dirt darkens it and raises its hairs
                        // (maFuzz: they fill the lay's grooves, the rope reads paler and duller), a left rope mildews. Kept yachts
                        // renew their running rigging every few seasons: the rope's own age, as kind 9's.
    float mCr = saturate(care);
    float mA = age >= 0.0 ? min(age, 1.5 / max(mCr, 0.05)) : 0.0;
    float mT = age >= 0.0 ? saturate(0.25 * (1.0 - exp(-mA / 0.75)) + 0.75 * (1.0 - exp(-mA / 18.0))) : timeK;
    float mD = age >= 0.0 ? saturate((1.0 - exp(-mA)) * (0.15 + 0.85 * (1.0 - mCr))) : dirtK;
    float mGrey = saturate(0.6 * sqrt(mD) + 0.45 * mT);
    maFuzz = saturate(0.8 * sqrt(mD) + 0.3 * mT);
    col = lerp(col, float3(0.162, 0.138, 0.107), 0.85 * mGrey);
    col = lerp(col, lerp(col, float3(0.430, 0.402, 0.332), 0.5), 0.35 * maFuzz);    // the hairs' pale halo
    col = lerp(col, col * 0.6, saturate(mD * (0.2 + 0.9 * vn)));
    float mMil = saturate((mD - 0.5) / 0.4) * smoothstep(0.5, 0.6, vn);
    col = lerp(col, float3(0.018, 0.019, 0.014), 0.8 * mMil);
    rough = lerp(rough, 0.95, maFuzz);
}
else if (surf == 20)    // Wrapped helm rim (the Veyrholm 69), local X is the steering shaft.
{
    // Compressed nap darkens at the recessed inner seam. A soft grazing
    // lift comes from the exposed fibres on either side of the stitching.
    float seam = 1.0 - smoothstep(43.55, 44.18, length(LP.yz));
    float nap = saturate(0.5 + (vn - 0.5) * 2.6);
    float grazing = pow(1.0 - saturate(abs(dot(n,V))), 3.0);
    col *= (0.85 + 0.24 * nap) * (1.0 - 0.34 * seam) * (1.0 + 0.31 * grazing);
    rough = clamp(R + 0.16 * (nap - 0.5) - 0.11 * seam, 0.48, 0.92);
}
else if ((surf >= 9 && surf <= 11) || (surf == 14 && age < 0.0))     // sailcloth, canvas (rope is above; webbing with Age unset): dingy, and on a neglected boat specks of mildew
{
    col = lerp(col, col * 0.8 + float3(0.035, 0.033, 0.026), ageK);
    float milCell = BHASH((floor(LP.xz / 0.6)) + float2(19.3, 47.9));
    float mil = (1.0 - saturate(care)) * ageK * step(0.9, milCell) * saturate(vn * 2.5 - 1.0);
    col = lerp(col, float3(0.05, 0.05, 0.04), 0.5 * mil);
}
if (surf == 13)        // black moulded plastic (texture loop, black plastic): see the block below, shared with M_BoatKit
{
float bpCav = 0.0;     // M_BoatKit: the trim sheet's cavities; here none (no detail map)
float2 bpP = hwP;      // cm, the hardware's projection across the face (rust lane)
// PLASTIC_WEAR >>> (texture loop, black plastic: docs/texloop-plastic; Tools/texloop/plastic/port.py mirrors these lines
// and scripts/import_hardware_kit.py copies them into M_BoatKit). Black moulded acetal and nylon (blocks, cam cleats,
// fairleads, ratchets, clutches): the sun chalks it grey on the faces that see the sky (the years, timeK; heavier and
// blotchy where it's left, dirtK), lake dust settles on the tops and in the hollows (dirtK), lines and hands polish the
// sharp edges back to a glossy black, and stress-whitened scuffs gather with use. Age unset: as before (no weathering).
float bpOn = step(0.0, age);
float bpNz = dot(n, V) < 0.0 ? -n.z : n.z;
float bpSky = saturate(0.5 + 0.5 * bpNz);                       // UV dose: the tops all of it, the sides half, undersides none
float2 bpQ = bpP / 1.2;
float bpN = 0.0;
for (int bpO = 0; bpO < 2; ++bpO)                               // 1.2 and 0.39 cm value noise: chalk comes off in wiped patches
{
    float2 bpI = floor(bpQ), bpF = smoothstep(0.0, 1.0, frac(bpQ));
    bpN += (bpO == 0 ? 0.65f : 0.35f) * lerp(lerp(frac(sin(dot(bpI, float2(31.7, 57.1))) * 4375.5), frac(sin(dot(bpI + float2(1, 0), float2(31.7, 57.1))) * 4375.5), bpF.x),
                                           lerp(frac(sin(dot(bpI + float2(0, 1), float2(31.7, 57.1))) * 4375.5), frac(sin(dot(bpI + float2(1, 1), float2(31.7, 57.1))) * 4375.5), bpF.x), bpF.y);
    bpQ = float2(bpQ.x * 0.8 - bpQ.y * 0.6, bpQ.x * 0.6 + bpQ.y * 0.8) * 3.1 + 7.7;
}
float bpChalk = bpOn * saturate(timeK * (0.25 + 1.3 * dirtK) * bpSky * sunF * (1.0 + (bpN - 0.5) * (0.4 + 1.2 * dirtK)));   // even if kept, blotchy if left
col = lerp(col, float3(0.190, 0.185, 0.172), (0.85 - 0.45 * saturate(care)) * bpChalk);  // chalk: a warm pale grey, matt;
rough = lerp(rough, lerp(0.82, 0.55, saturate(care)), bpChalk);   // a kept boat's is wiped with protectant: darker, satin
float bpDust = bpOn * dirtK * saturate(bpNz * 1.5) * (0.5 + 0.5 * bpCav) * (0.5 + 0.5 * bpN);
col = lerp(col, float3(0.13, 0.105, 0.075), 0.6 * bpDust);     // the lake's tan clay dust
rough = lerp(rough, 0.9, 0.5 * bpDust);
// Rope and hand polish on sharp edges (curvature from the normal's screen derivatives: radius under about 1.4 cm), close up.
float bpNear = 1.0 - smoothstep(150.0, 400.0, Depth);
float bpCurv = length(fwidth(n)) / max(length(fwidth(WP)), 0.01);
float bpPol = bpOn * saturate(timeK * 2.0) * saturate((bpCurv - 0.7) * 2.0) * bpNear * (0.6 + 0.4 * bpN);
col = lerp(col, C.rgb * 0.85, 0.85 * bpPol);
rough = lerp(rough, 0.2, 0.8 * bpPol);
// Scuffs: stress-whitened scratches, up to 1 mm wide, tapered, 0.5 to 1.2 cm long, one in some 1.5 cm cells (more with use).
float2 bpC = bpP / 1.5, bpCf = frac(bpC) - 0.5;
float bpH = frac(sin(dot(floor(bpC), float2(17.9, 83.3))) * 43758.5);
float2 bpDir = float2(cos(bpH * 31.4159), sin(bpH * 31.4159));
float bpAlong = dot(bpCf, bpDir) * 1.5, bpAcross = dot(bpCf, float2(-bpDir.y, bpDir.x)) * 1.5;
float bpLen = 0.25 + 0.35 * frac(bpH * 7.3), bpT = saturate(1.0 - abs(bpAlong) / bpLen);    // tapered at both ends, bent
bpAcross += (frac(bpH * 5.9) - 0.5) * 0.5 * bpAlong * bpAlong;
float bpScr = bpOn * bpNear * step(1.0 - 0.08 * saturate(4.0 * timeK) - 0.35 * timeK - 0.15 * dirtK, frac(bpH * 3.1))
    * (1.0 - smoothstep(0.03, 0.08, abs(bpAcross) / max(sqrt(bpT), 0.05))) * step(0.001, bpT) * (0.35 + 0.65 * frac(bpH * 11.3));
col = lerp(col, float3(0.085, 0.085, 0.082), 0.6 * bpScr);
rough = lerp(rough, 0.6, bpScr);
// Mildew: dark specks in the dust on a left boat (they show on the chalk).
float2 bpMc = bpP / 0.15;
float bpM = frac(sin(dot(floor(bpMc), float2(19.3, 47.9))) * 4375.5);
float bpMil = bpOn * saturate((dirtK - 0.6) / 0.4) * (1.0 - saturate(care)) * step(0.93, bpM) * saturate(bpN * 2.0 - 0.6)
    * (1.0 - smoothstep(0.25, 0.4, length(frac(bpMc) - 0.5)));    // round specks, under a millimetre
col = lerp(col, float3(0.02, 0.024, 0.016), 0.7 * bpMil);
// PLASTIC_WEAR <<<
}
if (surf == 15)        // smoked acrylic glazing (texture loop, acrylic): see the block below, shared with M_BoatKit and M_J22HeroGlass
{
float2 acP = hwP;      // cm, the projection across the pane
float acHaze = 0.0;
// ACRYLIC_WEAR >>> (texture loop, acrylic: docs/texloop-acrylic; Tools/texloop/acrylic/port.py mirrors these lines, and
// scripts/import_hardware_kit.py and scripts/import_j22_hero.py copy them). Smoked cast acrylic (PMMA) in portlights and
// hatches: the sun bleaches the tint a little and the years haze the face (a milky scatter, the gloss going; polishing
// takes some back), wiping leaves fine curved scratches, old panes craze in patches (a net of hairline cracks a few mm
// apart, silvery), lake water dries to rings of white mineral on the tops, and a left boat's panes carry a film of tan
// dust and dark mildew specks. Age unset: as before (no weathering).
float acOn = step(0.0, age);
float acNz = dot(n, V) < 0.0 ? -n.z : n.z;
float acSky = saturate(0.5 + 0.5 * acNz);
float acNear = 1.0 - smoothstep(150.0, 400.0, Depth);
float acPx = max(length(fwidth(acP)), 0.002);                    // cm a pixel spans across the pane
float2 acQ = acP / 2.5;
float acN = 0.0;
for (int acO = 0; acO < 2; ++acO)                                // 2.5 and 0.8 cm value noise: haze and dust come in wiped patches
{
    float2 acI = floor(acQ), acF = smoothstep(0.0, 1.0, frac(acQ));
    acN += (acO == 0 ? 0.65f : 0.35f) * lerp(lerp(frac(sin(dot(acI, float2(23.3, 71.9))) * 4375.5), frac(sin(dot(acI + float2(1, 0), float2(23.3, 71.9))) * 4375.5), acF.x),
                                           lerp(frac(sin(dot(acI + float2(0, 1), float2(23.3, 71.9))) * 4375.5), frac(sin(dot(acI + float2(1, 1), float2(23.3, 71.9))) * 4375.5), acF.x), acF.y);
    acQ = float2(acQ.x * 0.8 - acQ.y * 0.6, acQ.x * 0.6 + acQ.y * 0.8) * 3.1 + 4.1;
}
col *= lerp(float3(1.0, 1.0, 1.0), float3(1.5, 1.35, 1.15), acOn * 0.6 * timeK * acSky * sunF);   // the smoke dye bleaches toward bronze
acHaze = acOn * saturate(timeK * (0.12 + 0.55 * dirtK) * (1.0 - 0.5 * saturate(care)) * (0.6 + 0.4 * acSky) * sunF * (0.75 + 0.5 * acN));
col = lerp(col, float3(0.20, 0.205, 0.21), 0.55 * acHaze);      // haze: a milky scatter over the smoke
rough = lerp(rough, 0.32, acHaze);
coat *= 1.0 - 0.8 * acHaze;
float acDust = acOn * dirtK * saturate(acNz * 1.5) * (0.35 + 0.65 * acN);
col = lerp(col, float3(0.13, 0.105, 0.075), 0.45 * acDust);     // the lake's tan clay dust, on the tops
rough = lerp(rough, 0.7, 0.6 * acDust);
coat *= 1.0 - 0.7 * acDust;
// Crazing: a broken net of hairline cracks (cells about 2.5 mm) in patches (a 6 cm noise) that spread with the years, more on a
// left boat (no UV protectant, the wrong cleaners); the cracks scatter light, silvery, and the patch hazes with them.
float2 acZq = acP / 6.0, acZi = floor(acZq), acZf = smoothstep(0.0, 1.0, frac(acZq));
float acZn = lerp(lerp(frac(sin(dot(acZi, float2(53.1, 17.3))) * 4375.5), frac(sin(dot(acZi + float2(1, 0), float2(53.1, 17.3))) * 4375.5), acZf.x),
                  lerp(frac(sin(dot(acZi + float2(0, 1), float2(53.1, 17.3))) * 4375.5), frac(sin(dot(acZi + float2(1, 1), float2(53.1, 17.3))) * 4375.5), acZf.x), acZf.y);
float acCr = acOn * saturate((timeK - 0.3) / 0.5) * (0.45 + 0.55 * (1.0 - saturate(care)));
float acCrA = acCr * smoothstep(1.0 - acCr, 1.45 - acCr, acZn);
float acCrack = 0.0;
if (acCrA * acNear > 0.0)
{
    float2 acV = acP / 0.25, acVi = floor(acV), acVf = frac(acV);
    float acF1 = 8.0, acF2 = 8.0;
    for (int acY = -1; acY <= 1; ++acY)
        for (int acX = -1; acX <= 1; ++acX)
        {
            float2 acC = acVi + float2(acX, acY);
            float2 acJ = float2(frac(sin(dot(acC, float2(12.7, 31.1))) * 43758.5), frac(sin(dot(acC, float2(26.9, 18.3))) * 43758.5));
            float acD = length(float2(acX, acY) + acJ - acVf);
            acF2 = acD < acF1 ? acF1 : min(acF2, acD);
            acF1 = min(acF1, acD);
        }
    float acW = 0.006 / 0.25, acPw = acPx / 0.25;                    // 60 micron cracks, filtered to a pixel; a broken net
    acCrack = acCrA * acNear * (1.0 - smoothstep(0.0, max(acW, acPw), acF2 - acF1)) * min(1.0, acW / acPw * 2.5) * smoothstep(0.3, 0.7, acN);
}
col = lerp(col, float3(0.20, 0.205, 0.21), 0.35 * acCrA);
col = lerp(col, float3(0.42, 0.42, 0.41), 0.5 * acCrack);
rough = lerp(rough, 0.45, 0.4 * acCrA + 0.5 * acCrack);
coat *= 1.0 - 0.5 * acCrA;
// Wiping scratches: fine curved hairlines, 0.6 to 1.7 cm, one in a growing share of 1.2 cm cells (two offset layers).
float acScrK = acOn * acNear * (0.08 * saturate(4.0 * timeK) + 0.45 * timeK + 0.15 * dirtK);
float acScr = 0.0;
for (int acL = 0; acL < 2; ++acL)
{
    float2 acS = (acL == 0 ? acP : float2(acP.x * 0.6 - acP.y * 0.8, acP.x * 0.8 + acP.y * 0.6) + 0.6) / 1.2, acSf = frac(acS) - 0.5;
    float acH = frac(sin(dot(floor(acS), float2(17.9 + 3.0 * acL, 83.3))) * 43758.5);
    float2 acDir = float2(cos(acH * 31.4159), sin(acH * 31.4159));
    float acAl = dot(acSf, acDir) * 1.2, acAc = dot(acSf, float2(-acDir.y, acDir.x)) * 1.2;
    float acLen = 0.3 + 0.4 * frac(acH * 7.3), acT = saturate(1.0 - abs(acAl) / acLen);
    acAc += (frac(acH * 5.9) - 0.5) * 0.8 * acAl * acAl;           // bent: a wiping hand's arc
    float acSw = 0.006 * sqrt(acT);
    acScr = max(acScr, step(1.0 - acScrK, frac(acH * 3.1)) * step(0.001, acT) * (1.0 - smoothstep(0.0, max(acSw, acPx), abs(acAc)))
        * min(1.0, acSw / acPx * 2.5) * (0.4 + 0.6 * frac(acH * 11.3)));
}
col = lerp(col, float3(0.36, 0.36, 0.35), 0.45 * acScr);
rough = lerp(rough, 0.4, acScr);
// Water spots: lake water is hard and dries to rings of white mineral, 1 to 2.4 mm, where drops sit (tops, then sides).
float2 acWq = acP / 0.5, acWf = frac(acWq) - 0.5;
float acWh = frac(sin(dot(floor(acWq), float2(41.3, 29.9))) * 43758.5);
float acWr = 0.05 + 0.07 * frac(acWh * 7.7), acWd = length(acWf - (float2(frac(acWh * 3.3), frac(acWh * 5.1)) - 0.5) * 0.2) * 0.5;
float acWw = max(0.012, acPx);
float acSpot = acOn * step(1.0 - 0.18 * dirtK * (0.2 + 0.8 * saturate(acNz * 2.0)), acWh)
    * max(exp(-pow((acWd - acWr) / acWw, 2.0)) * min(1.0, 0.012 / acPx * 2.0), 0.12 * smoothstep(acWr, acWr - acWw, acWd));
col = lerp(col, float3(0.42, 0.41, 0.38), 0.5 * acSpot);
rough = lerp(rough, 0.6, acSpot);
// Mildew: dark specks in the dust on a left boat.
float2 acMc = acP / 0.15;
float acM = frac(sin(dot(floor(acMc), float2(19.3, 47.9))) * 4375.5);
float acMil = acOn * saturate((dirtK - 0.6) / 0.4) * (1.0 - saturate(care)) * step(0.95, acM) * saturate(acN * 2.0 - 0.6)
    * (1.0 - smoothstep(0.25, 0.4, length(frac(acMc) - 0.5)));
col = lerp(col, float3(0.02, 0.024, 0.016), 0.7 * acMil);
acHaze = saturate(acHaze + 0.5 * acCrA + 0.6 * acDust + 0.3 * acSpot);   // M_J22HeroGlass: how much less see-through
// ACRYLIC_WEAR <<<
if (DetailOn > .5)
{
    // INSERT_PANE
    float3 gx = hwAn.x > max(hwAn.y, hwAn.z) ? LY : LX;
    float3 gy = hwAn.z >= max(hwAn.x, hwAn.y) ? LY : cross(LX, LY);
    grad -= gx * glassBend.x + gy * glassBend.y;
}
}
if (surf == 8 && age >= 0.0)    // rubber and soft PVC with an age (texture loop, webbing and rubber): the block below, shared with M_BoatKit
{
float2 rbP = hwP;      // cm, the hardware's projection across the face (rust lane): x runs along a rub rail
// RUBBER_WEAR >>> (texture loop, webbing and rubber: docs/texloop-rubber; Tools/texloop/rubber/port.py mirrors these
// lines and scripts/import_hardware_kit.py copies them into M_BoatKit). Rubber and soft PVC (rub strakes, gaskets, the
// tiller extension's grip, the ratchet's sheave): the sun brings a waxy grey-brown bloom up through the surface (the
// years, timeK; heavier and blotchy when left, dirtK; a kept boat's is wiped with protectant, darker and satin), ozone
// cracks it across its length after a decade or two, the dock rubs it in streaks along its length, and lake dust and
// mildew settle on a left boat. Age unset: as before (the lines above).
float rbNz = dot(n, V) < 0.0 ? -n.z : n.z;
float rbSky = saturate(0.5 + 0.5 * rbNz);                       // UV dose: the tops all of it, the sides half, undersides none
float2 rbQ = rbP / 2.0;
float rbN = 0.0;
for (int rbO = 0; rbO < 2; ++rbO)                               // 2 and 0.65 cm value noise: the bloom comes and goes in patches
{
    float2 rbI = floor(rbQ), rbF = smoothstep(0.0, 1.0, frac(rbQ));
    rbN += (rbO == 0 ? 0.65f : 0.35f) * lerp(lerp(frac(sin(dot(rbI, float2(23.3, 71.9))) * 4375.5), frac(sin(dot(rbI + float2(1, 0), float2(23.3, 71.9))) * 4375.5), rbF.x),
                                           lerp(frac(sin(dot(rbI + float2(0, 1), float2(23.3, 71.9))) * 4375.5), frac(sin(dot(rbI + float2(1, 1), float2(23.3, 71.9))) * 4375.5), rbF.x), rbF.y);
    rbQ = float2(rbQ.x * 0.8 - rbQ.y * 0.6, rbQ.x * 0.6 + rbQ.y * 0.8) * 3.1 + 4.9;
}
float rbPale = saturate((dot(col, float3(0.3, 0.59, 0.11)) - 0.04) * 10.0);   // 0 black rubber, 1 a grey or white PVC
float rbBloom = saturate(timeK * (0.3 + 1.2 * dirtK) * rbSky * sunF * (1.0 + (rbN - 0.5) * (0.5 + 1.0 * dirtK)));
// black rubber blooms a waxy grey-brown; a pale PVC goes duller and yellower
col = lerp(col, lerp(float3(0.13, 0.12, 0.105), col * float3(1.02, 0.97, 0.85) + 0.015, rbPale), (0.85 - 0.6 * saturate(care)) * rbBloom);
rough = lerp(rough, lerp(0.92, 0.45, saturate(care)), rbBloom);
// Ozone cracks: short fine cracks across the part (one in some 0.35 x 0.9 cm cells, up to 0.8 cm long, slightly
// slanted), from a decade or so, more on the faces the sun sees; protectant slows them.
float rbNear = 1.0 - smoothstep(150.0, 400.0, Depth);
float rbCk = smoothstep(0.45, 0.85, timeK) * (1.0 - 0.85 * saturate(care)) * (1.0 - 0.7 * rbPale) * rbNear * (0.4 + 0.6 * rbSky);   // round 2: a kept boat's and PVC's hardly
float2 rbCq = rbP / float2(0.35, 0.9), rbCf = frac(rbCq) - 0.5;
float rbCh = frac(sin(dot(floor(rbCq), float2(41.9, 13.7))) * 43758.5);
float rbCl = 0.25 + 0.25 * frac(rbCh * 3.3);
float rbCx = rbCf.x - (frac(rbCh * 7.1) - 0.5) * 0.5 + 0.9 * rbCf.y * (frac(rbCh * 5.3) - 0.5) + 0.1 * sin(rbCf.y * 9.0 + rbCh * 20.0);   // slanted, kinked
float rbCrack = rbCk * (0.5 + 0.5 * frac(rbCh * 2.3)) * step(1.0 - 0.5 * rbCk, frac(rbCh * 11.7)) * (1.0 - smoothstep(0.04, 0.05 + 0.08 * rbCk, abs(rbCx)))
    * (1.0 - smoothstep(rbCl - 0.1, rbCl, abs(rbCf.y))) * saturate(rbN * 3.0 - 0.9 + rbCk);
col = lerp(col, float3(0.012, 0.011, 0.01), 0.85 * rbCrack);
rough = lerp(rough, 0.95, rbCrack);
// Dock rash: streaks along the part (one in some 6 x 0.35 cm cells, most of them within the first years, more with the years) on its upright faces: a grey
// abrasion on black rubber, a black mark on a pale PVC.
float2 rbS = rbP / float2(6.0, 0.35), rbSf = frac(rbS) - 0.5;
float rbH = frac(sin(dot(floor(rbS), float2(15.7, 77.3))) * 43758.5);
float rbT = saturate(1.0 - abs(rbSf.x + (frac(rbH * 3.7) - 0.5) * 0.4) / (0.2 + 0.25 * frac(rbH * 5.3)));
float rbW = (0.06 + 0.16 * frac(rbH * 9.1)) * sqrt(rbT);
float rbRash = (1.0 - smoothstep(rbW, rbW + 0.08, abs(rbSf.y + 0.15 * (frac(rbH * 2.9) - 0.5)))) * step(0.001, rbT)
    * step(1.0 - 0.25 * saturate(3.0 * timeK) - 0.5 * dirtK, frac(rbH * 7.7)) * (1.0 - saturate(abs(rbNz) * 1.5)) * (1.0 - smoothstep(400.0, 1200.0, Depth));
col = lerp(col, lerp(float3(0.13, 0.126, 0.12), float3(0.035, 0.033, 0.03), rbPale), 0.7 * (0.5 + 0.5 * frac(rbH * 13.1)) * rbRash);
rough = lerp(rough, 0.85, rbRash);
float rbDust = dirtK * saturate(rbNz * 1.5) * (0.5 + 0.5 * rbN);
col = lerp(col, float3(0.13, 0.105, 0.075), 0.7 * rbDust);     // the lake's tan clay dust
rough = lerp(rough, 0.9, 0.5 * rbDust);
// Mildew: dark specks on a left boat (they show on the bloom).
float2 rbMc = rbP / 0.15;
float rbM = frac(sin(dot(floor(rbMc), float2(19.3, 47.9))) * 4375.5);
float rbMil = saturate((dirtK - 0.6) / 0.4) * (1.0 - saturate(care)) * step(0.92, rbM) * saturate(rbN * 2.0 - 0.6)
    * (1.0 - smoothstep(0.25, 0.4, length(frac(rbMc) - 0.5)));
col = lerp(col, float3(0.02, 0.024, 0.016), 0.7 * rbMil);
// RUBBER_WEAR <<<
}
if (surf == 14)        // woven webbing's ribs: the warp yarns along the strap, 1.2 mm apart, shade the weave close up (any age)
{
    float wbRib = abs(sin(3.14159 * hwP.y / 0.12));
    float wbWeft = abs(sin(3.14159 * (hwP.x + 0.06 * step(0.5, frac(hwP.y / 0.24))) / 0.12));   // the weft crossing, offset row to row
    col *= lerp(1.0, (0.7 + 0.45 * sqrt(wbRib)) * (0.85 + 0.2 * wbWeft), 1.0 - smoothstep(100.0, 300.0, Depth));
}
if (surf == 14 && age >= 0.0)    // woven polyester webbing (texture loop, webbing and rubber): hiking straps, the spare vests' straps
{
float2 wbP = hwP;
// WEBBING_WEAR >>> (docs/texloop-rubber; Tools/texloop/rubber/port.py mirrors these lines). The sun bleaches the dye
// (black goes a brownish charcoal, colours greyer and paler), feet and hands raise a pale fuzz of broken filaments, grit
// works into the weave, the cut edges fray, and a left strap grows black mildew in clusters. A kept boat replaces its
// straps every eight years or so, so the years count only so far.
float wbNz = dot(n, V) < 0.0 ? -n.z : n.z;
float wbSky = saturate(0.5 + 0.5 * wbNz);
float2 wbQ = wbP / 3.0;
float wbN = 0.0;
for (int wbO = 0; wbO < 2; ++wbO)                               // 3 and 1 cm value noise
{
    float2 wbI = floor(wbQ), wbF = smoothstep(0.0, 1.0, frac(wbQ));
    wbN += (wbO == 0 ? 0.65f : 0.35f) * lerp(lerp(frac(sin(dot(wbI, float2(29.3, 53.9))) * 4375.5), frac(sin(dot(wbI + float2(1, 0), float2(29.3, 53.9))) * 4375.5), wbF.x),
                                           lerp(frac(sin(dot(wbI + float2(0, 1), float2(29.3, 53.9))) * 4375.5), frac(sin(dot(wbI + float2(1, 1), float2(29.3, 53.9))) * 4375.5), wbF.x), wbF.y);
    wbQ = float2(wbQ.x * 0.8 - wbQ.y * 0.6, wbQ.x * 0.6 + wbQ.y * 0.8) * 3.0 + 6.1;
}
float wbTime = timeK * (1.0 - 0.5 * smoothstep(0.6, 0.95, saturate(care)) * saturate(age / 8.0));
float wbLum = dot(col, float3(0.3, 0.59, 0.11));
float wbFade = saturate(wbTime * (0.55 + 0.45 * wbSky) * sunF * (0.8 + 0.4 * wbN));
col = lerp(col, lerp(float3(wbLum, wbLum, wbLum), col, 0.4) * 0.9 + float3(0.1, 0.078, 0.055), 0.8 * wbFade);
float wbFuzz = saturate(wbTime * (0.6 + 0.9 * dirtK)) * saturate(wbN * 2.2 - 0.4);
col = lerp(col, col + float3(0.06, 0.06, 0.057), 0.6 * wbFuzz);
rough = lerp(rough, 0.97, wbFuzz);
float wbDirt = dirtK * (0.5 + 0.5 * wbN);
col = lerp(col, col * 0.75 + float3(0.04, 0.032, 0.02), 0.7 * wbDirt);   // grit and lake silt in the weave
// Frayed edges: the cut and rubbed edges (curvature from the normal's screen derivatives), close up.
float wbNear = 1.0 - smoothstep(150.0, 400.0, Depth);
float wbCurv = length(fwidth(n)) / max(length(fwidth(WP)), 0.01);
float wbFray = saturate((wbTime - 0.3) * 2.5) * saturate((wbCurv - 0.7) * 2.0) * wbNear * (0.4 + 0.6 * dirtK) * (0.5 + 0.5 * wbN);
col = lerp(col, col + float3(0.07, 0.066, 0.06), 0.8 * wbFray);
rough = lerp(rough, 1.0, wbFray);
// Mildew: black specks in clusters on a left strap.
float2 wbMc = wbP / 0.2;
float wbM = frac(sin(dot(floor(wbMc), float2(19.3, 47.9))) * 4375.5);
float wbMil = saturate((dirtK - 0.45) / 0.35) * (1.0 - saturate(care)) * step(0.88, wbM) * saturate(wbN * 2.5 - 1.0)
    * (1.0 - smoothstep(0.25, 0.42, length(frac(wbMc) - 0.5)));
col = lerp(col, float3(0.018, 0.022, 0.014), 0.85 * wbMil);
// WEBBING_WEAR <<<
}
// Frigate polish: a man-of-war's oil paint has no clear coat, so the gelcoat's chalking (gel, above) passes it by and at
// Age 2 her paint looked new in the PC's #840 stills. PaintWear (import_frigate.py sets 1 on her painted slots; 0, the
// default, on every other boat) wears it at the scale it reads from a few metres, by ageK (so Age and Care steer it): the
// paint rubbed thin in soft 5-20 cm patches (flatter, the timber's brown showing through) and grime run down the upright
// faces in streaks a few centimetres wide.
if (PaintWear > 0.0 && (surf == 1 || surf == 5))
{
    float pwK = saturate(PaintWear) * saturate(ageK * 3.0);
    float2 pwQ = hwP / 14.0 + 7.1;
    float pwN = 0.0;
    for (int pwO = 0; pwO < 2; ++pwO)
    {
        float2 pwI = floor(pwQ), pwF = smoothstep(0.0, 1.0, frac(pwQ));
        pwN += (0.65f - 0.3f * pwO) * lerp(lerp(BHASH((pwI) + float2(23.3, 71.9)), BHASH((pwI + float2(1, 0)) + float2(23.3, 71.9)), pwF.x),
                                          lerp(BHASH((pwI + float2(0, 1)) + float2(23.3, 71.9)), BHASH((pwI + float2(1, 1)) + float2(23.3, 71.9)), pwF.x), pwF.y);
        pwQ = float2(pwQ.x * 0.8 - pwQ.y * 0.6, pwQ.x * 0.6 + pwQ.y * 0.8) * 2.7 + 3.1;
    }
    float pwThin = pwK * smoothstep(0.56, 0.70, pwN + 0.25 * (vn - 0.5));
    col = lerp(col, lerp(float3(0.20, 0.13, 0.07), col, 0.35), 0.5 * pwThin);
    rough = lerp(rough, min(rough + 0.15, 0.9), pwThin);
    // run-down grime on the upright faces (hwP.y is up there): 3 cm across, about 80 cm long
    float2 rdQ = float2(hwP.x / 3.0, hwP.y / 80.0) + 1.9, rdI = floor(rdQ), rdF = smoothstep(0.0, 1.0, frac(rdQ));
    float rdN = lerp(lerp(BHASH((rdI) + float2(17.9, 43.3)), BHASH((rdI + float2(1, 0)) + float2(17.9, 43.3)), rdF.x),
                     lerp(BHASH((rdI + float2(0, 1)) + float2(17.9, 43.3)), BHASH((rdI + float2(1, 1)) + float2(17.9, 43.3)), rdF.x), rdF.y);
    rdN = lerp(rdN, 0.5, smoothstep(1.0, 2.5, hwPx / 3.0));          // under a pixel: their mean, not shimmer
    float rdK = pwK * (1.0 - smoothstep(0.5, 0.8, abs(n.z))) * smoothstep(0.55, 0.85, rdN);
    col *= 1.0 - 0.25 * rdK;
    rough = lerp(rough, min(rough + 0.1, 0.9), rdK);
}
float cav = teakCavity; // the detail's cavities: grime and standing water collect there
if (DetailOn > 0.5 && surf > 0 && surf != 13 && surf != 15 && surf != 21)
{
    // (J-Class 15: her own maps fade nearer, as her slice 11 card has them: bronze 0.8-3 m, manila 0.6-2.5 m.)
    float fadeN = (surf == 16 || surf == 19) ? 80.0f : surf == 17 ? 60.0f : 150.0f, fadeF = (surf == 16 || surf == 19) ? 300.0f : surf == 17 ? 250.0f : 600.0f;
    float fadeD = 1.0 - saturate((Depth - fadeN) / (fadeF - fadeN));
    float2 tile = (surf == 16 || surf == 19) ? float2(0.1f, 0.1f) : surf == 17 ? float2(0.06f, 0.03f) : (surf == 2 || surf == 3 || surf == 12) ? float2(0.1, 0.1) : surf == 4 ? float2(0.2, 0.2) : (surf == 6 || surf == 7) ? float2(0.25, 0.125)
        : surf == 8 ? float2(0.08, 0.08) : surf == 9 ? float2(0.02, 0.02) : surf == 10 ? float2(0.04, 0.04) : surf == 11 ? float2(0.05, 0.05) : surf == 14 ? float2(0.02, 0.02) : float2(0.25, 0.25);
    // (Typed: docs/lee-topside-patch/, a conditional between bare literals is a double in DXC, and Metal's ray-tracing hit
    // shaders refuse FP64: the material had fallen back to the default on High.)
    float strength = (surf == 3 ? 0.35f + 0.65f * timeK : surf == 4 ? 0.5f : surf == 5 ? 0.7f : (surf == 11 || surf == 14) ? 0.8f : 1.0f) * fadeD;   // polished stainless: brushing shows with time
    if (surf == 20) tile = float2(0.062f, 0.062f);    // the 69's suede: the rubber's fine pebble
    float3 LZ = cross(LX, LY);
    float3 bw = pow(abs(float3(dot(n, LX), dot(n, LY), dot(n, LZ))), 4.0);
    bw /= bw.x + bw.y + bw.z + 1e-5;
    float3 lpm = LP / 100.0;
    if (surf == 1 || surf == 5)
    {
        // Fourfold slope encoding in T_Detail_Gelcoat_N. A slow phase shift
        // interrupts the repeats without introducing a seam across projections.
        strength *= .25;
        lpm += .013 * float3(tone, wln, vn);
    }
    bool upG = gAxis == 1, acrossG = gAxis == 2;   // the grain up the part (masts), or athwartships (the frigate's beams)
    float2 uv0 = (upG ? lpm.zy : lpm.yz) / tile, uv1 = (upG ? lpm.zx : lpm.xz) / tile, uv2 = (acrossG ? lpm.yx : lpm.xy) / tile;
    if (Surface > 17.5) uv2 = (LUV2 + ldOfs) / tile;    // a laid deck: the teak's grain along each plank, from its own place
    float3 a0 = upG ? LZ : LY, b0 = upG ? LY : LZ, a1 = upG ? LZ : LX, b1 = upG ? LX : LZ, a2 = acrossG ? LY : LX, b2 = acrossG ? LX : LY;
    float4 n0 = float4(0.5, 0.5, 1.0, 1.0), n1 = n0, n2 = n0, m0 = float4(0.5, 0.5, 0.5, 0.5), m1 = m0, m2 = m0;
    SamplerState DS = View.MaterialTextureBilinearWrapedSampler;
#define BOAT_TRI(T, o0, o1, o2) o0 = Texture2DSample(T, DS, uv0); o1 = Texture2DSample(T, DS, uv1); o2 = Texture2DSample(T, DS, uv2)
    // Surface is a parameter (uniform), or in a pack (M_BoatPacked) uniform over each triangle, so one pair is sampled.
    if (surf == 2) { BOAT_TRI(TNonSkidN, n0, n1, n2); BOAT_TRI(TNonSkidM, m0, m1, m2); }
    else if (surf == 3 || surf == 4 || surf == 12) { BOAT_TRI(TMetalN, n0, n1, n2); BOAT_TRI(TMetalM, m0, m1, m2); }
    else if (surf == 6) { BOAT_TRI(TWoodN, n0, n1, n2); BOAT_TRI(TWoodM, m0, m1, m2); }
    else if (surf == 7) { BOAT_TRI(TTeakN, n0, n1, n2); BOAT_TRI(TTeakM, m0, m1, m2); }
    else if (surf == 8 || surf == 20) { BOAT_TRI(TRubberN, n0, n1, n2); }
    else if (surf == 9) { BOAT_TRI(TBraidN, n0, n1, n2); }
    else if (surf == 10) { BOAT_TRI(TSailclothN, n0, n1, n2); }
    else if (surf == 11 || surf == 14) { BOAT_TRI(TCanvasN, n0, n1, n2); }   // webbing: the canvas weave at 2 cm (no new map)
    else if (surf == 16 || surf == 17 || surf == 19) { BOAT_TRI(TOwnN, n0, n1, n2); BOAT_TRI(TOwnM, m0, m1, m2); }   // the slot's own maps (J-Class; the frigate's iron)
    else { BOAT_TRI(TGelcoatN, n0, n1, n2); BOAT_TRI(TGelcoatM, m0, m1, m2); }
#undef BOAT_TRI
    float4 m = m0 * bw.x + m1 * bw.y + m2 * bw.z;
    float2 d0 = (n0.xy * 2.0 - 1.0) * strength, d1 = (n1.xy * 2.0 - 1.0) * strength, d2 = (n2.xy * 2.0 - 1.0) * strength;
    grad -= bw.x * (d0.x * a0 + d0.y * b0) + bw.y * (d1.x * a1 + d1.y * b1) + bw.z * (d2.x * a2 + d2.y * b2);
    if (surf == 20)
    {
        float fibre = bw.x * d0.y + bw.y * d1.y + bw.z * d2.y;
        col *= 1.0 + clamp(fibre * 1.8, -0.17, 0.17);
    }
    else if (surf == 2)                  // non-skid (texture loop): dust packed in the grooves, grit, mildew; the years polish the tops
    {
        cav = (1.0 - m.r) * fadeD;
        col *= lerp(1.0, 0.80 + 0.24 * m.r, fadeD);                                   // the grooves' own shade
        col = lerp(col, nsDirt, 0.55 * sqrt(saturate(dirt)) * cav);
        float nsGh = BHASH((floor(LP.xy / 0.09)) + float2(27.1, 61.7));    // 0.9 mm grit cells
        col = lerp(col, float3(0.11, 0.105, 0.09), 0.6 * step(1.0 - 0.30 * dirt, nsGh) * (1.0 - 0.6 * m.r) * fadeD);
        float nsMh = BHASH((floor(LP.xy / 0.12)) + float2(19.3, 47.9));    // 1.2 mm mildew cells
        col = lerp(col, float3(0.025, 0.026, 0.022), 0.85 * step(1.0 - 0.12 * saturate(dirt * 2.2 - 1.2), nsMh) * cav);
        float nsTop = m.g * saturate(timeK * 1.5) * fadeD;
        col = lerp(col, lerp(col, C.rgb, 0.5) * 1.05, nsTop);
        rough = saturate(rough + fadeD * (0.12 * (1.0 - m.r) - 0.15 * m.g) + 0.2 * dirt * cav - 0.18 * nsTop);
    }
    else if (surf == 3 || surf == 4 || surf == 12)     // brushing streaks in the gloss; stainless tea-stains in its pits first
    {
        cav = m.b * fadeD;
        col *= lerp(1.0, lerp(0.94 - 0.04 * timeK, 1.04 + 0.02 * timeK, m.r), fadeD);   // scratches show more with time
        float buff = surf == 3 ? .17f : .29f;
        rough = clamp(rough + fadeD * ((m.g - .5) * (buff + .25 * timeK) + m.b * .19)
                      + (vn - .5) * .052, .085, 1.0);
        float pitK = cav * dirtK * (0.45 + 0.55 * salt);     // tea stain (stainless) or oxide powder (aluminium) in the pits first
        col = surf == 3 ? lerp(col, col * float3(0.84, 0.64, 0.44), 0.7 * pitK) : lerp(col, float3(0.80, 0.80, 0.78), 0.6 * pitK);
        metChalk = surf == 4 ? saturate(metChalk + 0.6 * pitK) : metChalk;
        float pit = surf == 12 ? saturate(cav * (age >= 0.0 ? saturate((age - 1.0) / 12.0) * (1.0 - 0.7 * saturate(care)) : ageK)) : 0.0f;
        col = lerp(col, hwRust, pit);     // steel rusts in its pits first
        metalOut *= 1.0 - pit;
    }
    else if (surf == 6)                  // varnished wood: the figure under the film, open pores
    {
        cav = m.g * fadeD;
        col *= lerp(1.0, lerp(0.70, 1.16, m.r), fadeD);
        col = lerp(col, col * 0.8, m.g * woodFail * fadeD);   // bare, failed wood: its open pores and checks go dark
    }
    else if (surf == 7)                  // weathered teak: pale latewood, dark checks (black as it's neglected)
    {
        cav = saturate(m.g + (1.0 - m.b) * 0.5) * fadeD;
        float skT = saturate(timeK * 3.0) * step(0.0, age);     // silvered teak: the latewood ridges stand out
        col *= lerp(1.0, lerp(0.72 - 0.10 * skT, 1.15 - 0.06 * skT, m.r), fadeD);
        rough = saturate(rough + fadeD * 0.1 * m.g);
        col = lerp(col, float3(0.0275, 0.026, 0.023), m.g * saturate(0.3 + dirtK) * fadeD);
    }
    else if (surf == 1 || surf == 5)     // gelcoat and paint: orange peel, buffing scratches catching the light
    {
        float buff = m.g - 0.5;
        float scuffs = m.r * (0.42 + 0.76 * ageK);
        rough = saturate(rough + fadeD * (buff * 0.15 + scuffs * 0.18));
        if (grp > 0.0)
        {
            // Separate specular blur and loss of polish. Fine defects affect the
            // reflection first. Only deep pinholes retain visible dirt.
            float pits = m.b * fadeD;
            finishDelta = fadeD * (0.115 * buff + 0.23 * scuffs) + 0.26 * pits;
            haze = fadeD * scuffs * 0.54 + pits * 0.66;
            col *= 1.0 - pits * (0.075 + 0.24 * dirt);
        }
    }
    else if (surf == 16)                 // cast bronze (T_JClass_CastBronze: R 0 in a pit, G roughness, B height): the sand's pits and
    {                                    // casting pores keep their patina whatever the polish, dark with the years, and verdigris first
        cav = (1.0 - m.r) * fadeD;
        rough = saturate(rough + fadeD * (m.g - 0.5) * 0.2);
        float pitP = cav * saturate(0.3 + bzDark);
        col = lerp(col, lerp(float3(0.117, 0.054, 0.021), float3(0.034, 0.021, 0.012), bzDark), pitP);
        float pitV = saturate(cav * 1.5) * bzVerd;
        col = lerp(col, float3(0.117, 0.305, 0.216), pitV);
        metalOut *= 1.0 - max(0.3 * pitP, pitV);
        rough = lerp(rough, 0.9, pitV);
    }
    else if (surf == 19)                 // the frigate's cast iron over the cast bronze's sand map (R 0 in a pit, G roughness): rust in the
    {                                    // pits, a matt brown, more of it the dirtier she is
        cav = (1.0 - m.r) * fadeD;
        rough = saturate(rough + fadeD * (m.g - 0.5) * 0.25);
        col = lerp(col, float3(0.10, 0.042, 0.018), cav * ciDirt);
        metalOut *= 1.0 - 0.6 * cav;
    }
    else if (surf == 17)                 // manila (T_JClass_Manila: R the fibres' tone, G hairs, B height): light and dark fibres along
    {                                    // the strand, broken hairs catching the light within 2 m (more on an old rope), dirt in the lay
        cav = (1.0 - m.b) * 0.6 * fadeD;
        float lay = lerp(0.3, 0.1, maFuzz);
        col *= lerp(1.0, 1.0 - 0.5 * lay + m.r * lay, fadeD);
        float hair = m.g * (0.3 + 0.9 * maFuzz) * (1.0 - smoothstep(40.0, 200.0, Depth));
        col = lerp(col, col * 1.25, saturate(hair));
    }
}
// A laid deck (above): each piece's tint, then the black caulking in the seams (matt, where grime and water collect); far
// off, where a seam is under a pixel, its share of the deck darkens the teak instead.
if (Surface > 17.5)
{
    col *= lerp(1.0, ldTint, ldTintK);
    col = lerp(col, LaidCaulk.rgb, ldAvg);
    col = lerp(col, LaidCaulk.rgb, ldSeen);
    rough = lerp(rough, 0.85, ldSeen);
    cav = max(cav, 0.8 * ldSeen);
}
// Wet: standing water darkens the cavities first (non-skid grooves, checks, pores).
col *= 1.0 - 0.3 * cav * wetAll;
// Rain deck (docs/rain-deck): puddles in the deck's low spots (the grime noise's lows on level surfaces, filling with
// MPC_Boat Puddle), a still mirror: darker, glossy, the deck's texture drowned. While it rains (Rain) each drop rings the
// puddles and the wet deck (a ring growing and fading in each 22 cm cell, its own phase), and beads stand on level
// gelcoat and on the metal fittings.
float level = saturate((n.z - 0.92) * 12.5) * (1.0 - Metal);
float pudK = level * (1.0 - smoothstep(Puddle * 0.62 - 0.04, Puddle * 0.62 + 0.02, vn)) * step(0.02, Puddle);
float rainK = saturate(Rain);
grad = lerp(grad, float3(0.0, 0.0, 0.0), pudK);                      // a puddle's surface is flat water
// rain-fade: the rings and beads fade out from 2 to 3 m and aren't computed past it (0.2 ms on the Mac's storm view,
// for detail nobody sees from there); the puddles' darkening and gloss stay at every distance.
float rfade = rainK * (1.0f - saturate((Depth - 200.0f) / 100.0f));
float rring = 0.0f, rbead = 0.0f;
[branch] if (rfade > 0.0f)
{
    float2 rc = LP.xy / 14.0;                                        // (22 cm cells, 7 cm rings 3.5 mm wide were under a pixel)
    float2 rci = floor(rc), rcf = frac(rc) - 0.5;
    float rh = BHASH((rci) + float2(41.7, 19.3));
    float rph = frac(Time * (1.1 + 0.5 * rh) + rh * 7.0);
    float2 roff = float2(frac(rh * 13.1), frac(rh * 5.7)) * 0.5 - 0.25;
    float rdist = length(rcf - roff) * 14.0;                             // cm from the drop
    rring = exp(-pow((rdist - rph * 5.0) / 0.6, 2.0)) * (1.0 - rph) * rfade * max(pudK, 0.5 * deckWet);
    grad += ((rcf - roff).x * LX + (rcf - roff).y * LY) / max(rdist / 14.0, 1e-3) * rring * 0.8;
    float2 rbq = (abs(n.z) > 0.7 ? LP.xy : float2(LP.x + LP.y, LP.z)) / 0.8;
    float2 rbf = frac(rbq) - 0.5;
    float rbh = BHASH((floor(rbq)) + float2(23.17, 61.3));
    rbead = (1.0 - smoothstep(0.14 + 0.16 * rbh, 0.2 + 0.16 * rbh, length(rbf))) * step(0.5, rbh) * rfade * (1.0 - pudK)
        * max(level * gel, Metal * 0.8);
    grad += (rbf.x * LX + rbf.y * LY) * rbead * 1.2;
}
col *= (1.0 - 0.3 * pudK) * (1.0 + 0.4 * rring);
wetAll = saturate(max(wetAll, max(pudK, rbead)));
// Storm look 2 (docs/storm-look/green-water/): a sea come aboard (MPC_Boat Wash, 0..1, draining in a couple of seconds;
// WashSide -1 the port rail, +1 starboard, 0 over the bow, from FGreenWater): a sheet of water running aft over the deck
// at about a metre a second and off to leeward, dark and glossy, its surface in ripples that run with it (the sole too: it
// drains through the cockpit). The ripples fade out from 3 to 6 m; nothing is computed without a sea aboard.
float washK = saturate(Wash) * up * (1.0 - Metal);
[branch] if (washK > 0.001)
{
    float ws = WashSide;
    washK *= lerp(1.0, smoothstep(-20.0, 30.0, LP.y * sign(ws)), abs(ws));   // that rail's half of the deck
    // Deck runoff (docs/deck-runoff/): draining to a rail (the pawn eases WashSide to the low one), the ripples run toward it.
    float wph = LP.x / 2.5 - LP.y * ws / 3.0 + Time * 40.0 + 1.3 * sin(LP.y / 9.0 + Time * 3.0);
    float wrip = sin(wph) * (0.6 + 0.4 * sin(LP.y / 4.0 - Time * 7.0 + LP.x / 11.0));
    grad += (LX * wrip * 0.35 - LY * ws * 0.1) * washK * (1.0 - saturate((Depth - 300.0) / 300.0));
    col *= 1.0 - 0.25 * washK;
    wetAll = saturate(max(wetAll, washK));
}
// Spray hull (docs/spray-hull): below the wet line the topsides carry a water film, a fifth darker even on gelcoat that
// takes up no water (the film's own absorption and the shore it reflects); beads stand in the band's top 8 cm, drips run
// down from the line, and after spray and slams (MPC_Boat SprayWet) beads spatter up the side above it.
float side = 1.0 - up;
float below = wetLine - WP.z;                                      // cm under the ragged line (negative above it)
float2 bq = float2(LP.x + LP.y, WP.z) / 0.9;                       // a bead every ~9 mm, anchored to the hull
float2 bi = floor(bq), bf = frac(bq) - 0.5;
float bh = BHASH((bi) + float2(17.31, 91.7)), br = 0.18 + 0.2 * frac(bh * 7.13);
float beadAt = (1.0 - smoothstep(br - 0.06, br, length(bf))) * step(0.4, bh);
float spatter = saturate(SprayWet) * (1.0 - smoothstep(0.0, 30.0 + 40.0 * saturate(SprayWet), -below)) * step(below, 0.0);
float bead = beadAt * side * max(wet * (1.0 - smoothstep(0.0, 8.0, below)), spatter * step(0.8, bh));
float dlane = (LP.x + LP.y * 0.7) / 1.6;
float dh = BHASH(float2(floor(dlane) * 37.7, 7.0));
float drip = side * wet * step(0.7, dh) * (1.0 - smoothstep(0.04, 0.14, abs(frac(dlane) - 0.5))) * (1.0 - smoothstep(3.0, 3.0 + 14.0 * frac(dh * 3.7), below));
float film = wet * side;
col *= 1.0 - 0.20 * film * (1.0 - Metal) - 0.10 * drip;
wetAll = saturate(max(wetAll, max(bead, drip)));
grad += (bf.x * LX + bf.y * float3(0.0, 0.0, 1.0)) * bead * 1.4;   // each bead a small dome: its own glint
// Realism audit 9 (docs/realism-audit-1022, the hull's half): a boat sits in the water, not on it.
// - Contact: the topsides' last few centimetres over the water see little sky (the water and the hull's own flare
//   shade them) and take the water's dark bounce: a soft band darkening toward the waterline.
// - The water in the hull: where the gelcoat's reflection points down at the water (below, the lobe is roughened so
//   Lumen skips its screen traces, docs/lee-topside-patch), the reflection a smooth hull shows is the water's dark olive,
//   most at a grazing look (Fresnel). Drawn into the colour here, since the traced reflection there is skipped.
float aboveW = WP.z - WaterZ;                                      // cm over the water surface
float contact = side * (1.0 - smoothstep(0.0, 25.0, aboveW)) * step(-4.0, aboveW) * (1.0 - Metal);
col *= 1.0 - 0.45 * contact;
// Gelcoat (docs/gelcoat): the reflection is left to Lumen down to 15 deg under the horizon (the `guard` below), so the
// water's olive goes in only past it.
float3 rvw = reflect(-V, dot(n, V) < 0.0 ? -n : n);
// The enclosed deck fittings reflect the liner and wood below them. The
// hull's water guard would extinguish those highlights on vertical faces.
#ifdef J22_FITTINGS
float belowHorizon = 0.0;
#elif defined(FLEET_SURFACE)
bool fleetActive = GetPrimitiveData(Parameters).CustomPrimitiveData[0].x > 0.5;
bool deckReflection = fleetActive && IsHull < 0.5 && aboveW > 12.0 &&
                      (surf == 3 || surf == 4 || surf == 6 || surf == 13 || up > 0.1);
float belowHorizon = deckReflection ? 0.0f : -rvw.z;
#else
float belowHorizon = -rvw.z;
#endif
// docs/gelcoat-rt: the lobe is rough enough for the radiance cache (and the haze weight is 0: Lumen traces any hazy pixel)
// by 12 deg under the horizon, as before docs/gelcoat; the water's olive keeps its later start (seeW).
float guard = saturate((belowHorizon - 0.08) * 6.0), seeW = saturate((belowHorizon - 0.25) * 4.0);
float seeWater = seeW * side * (1.0 - smoothstep(0.0, 120.0, aboveW));
float fresW = 0.04 + 0.96 * pow(1.0 - saturate(abs(dot(n, V))), 5.0);
col = lerp(col, float3(0.045, 0.06, 0.05), seeWater * (0.18 + 0.6 * fresW) * max(gel, 0.3) * (1.0 - Metal));
// @BOAT_FINISH@
// Corner grime (docs/gelcoat): the global distance field 8 and 24 cm off the surface (0 in a corner, the offset in the
// open) darkens where dirt settles and the sky can't reach, and dulls the coat there. docs/gelcoat-cost: sampled here, only
// within 8 m (the grime fades out from 4 m), and never in Lumen's surface-cache capture or the ray-traced hits; GDF is
// unused (a DistanceToNearestSurface node wired in so the material includes the global distance field).
float AO = 1.0;
#if !RAYHITGROUPSHADER && !defined(LUMEN_CARD_CAPTURE)
[branch] if (Depth < 800.0 && Metal < 0.5 && Grain < 0.5)
{
    float3 tw = GetTranslatedWorldPosition(Parameters), nf = dot(n, V) < 0.0 ? -n : n;
    AO = sqrt(saturate(GetDistanceToNearestSurfaceGlobal(tw + nf * 8.0) / 8.0) * saturate(GetDistanceToNearestSurfaceGlobal(tw + nf * 24.0) / 24.0));
}
#endif
float cornerK = (1.0 - AO) * (1.0 - smoothstep(400.0, 800.0, Depth)) * (1.0 - Metal) * (1.0 - Grain);
#ifdef FLEET_SURFACE
cornerK *= 1.0 - mappedDeck;
#endif
// White returns bounce light back into the recess. A clean fillet should
// keep its glint even when the distance field cannot resolve the radius.
cornerK *= lerp(1.0, 0.46 + 0.48 * saturate(dirt), grp);
col *= 1.0 - 0.45 * cornerK;
float3 base = col * lerp(1.0, 1.0 - 0.55 * Porosity, wetAll);
AlbedoOut = base * (1.0 - metalOut * (1.0 - metChalk));   // metChalk: oxide powder on aluminium is a white dielectric
F0Out = lerp(float3(0.04, 0.04, 0.04), base, metalOut * (1.0 - metChalk));
RoughOut = lerp(rough, lerp(0.06, rough, 0.25 + 0.4 * saturate(NonSkid)), wetAll * (1.0 - Metal)); // wet non-skid stays satin
// A water film is a clear coat of its own: the second (gloss) lobe grows where the surface is wet.
// Rain deck: a puddle is a mirror (sharper on High and Ultra); rain on metal tightens its gloss between the beads.
RoughOut = lerp(RoughOut, DetailOn > 0.5 ? 0.012f : 0.03f, pudK);
RoughOut = lerp(RoughOut, RoughOut * 0.7, 0.6 * rainK * Metal);
// Gelcoat (docs/gelcoat): the clear coat at 0.85 (was 0.6: the gelcoat read matte), so hull and deck mirror the sky and
// shore. The rounded sheer and other convex edges (curvature from the normal's screen derivatives: under ~3 cm radius)
// take a crisp highlight.
CoatOut = saturate(coat * 0.85 + wetAll * 0.5 * (1.0 - Metal) + 0.4 * pudK);
float edgeK = 0.0;
#if !RAYHITGROUPSHADER && !defined(LUMEN_CARD_CAPTURE)
edgeK = length(fwidth(n)) / max(length(fwidth(WP)), 0.01);
#endif
float sheer = lerp(smoothstep(0.12, 0.35, edgeK), smoothstep(.065, .25, edgeK), grp)
            * (1.0 - smoothstep(150.0, 900.0, Depth)) * gel * (1.0 - ox);
RoughOut = lerp(RoughOut, min(RoughOut, 0.1), sheer);
CoatOut = max(CoatOut, sheer);
if (grp > 0.0)
{
    // The polished skin, broader pigmented base and wet film respond separately.
    // Let the sky and shoreline define the highlight, including on dark inlays.
    float deck = smoothstep(.25, .28, R);
    float dull = saturate(ox + .28 * scuff + .24 * grime);
    float skin = FilmR + .026 + .033 * deck + .032 * (tone-.5) + .045 * (vn-.5);
    skin += finishDelta + .23 * dull + .08 * cornerK;
    skin = lerp(skin, min(skin, .055 + .15 * dull), .62 * sheer);
    FinishOut = lerp(FilmR, lerp(clamp(skin,.042,.42), .034, wetAll), grp);
    float loss = saturate(haze + .26 * dull);
    CoatOut *= 1.0 - grp * (1.0 - wetAll) * (.105 + loss * .84);
    RoughOut = lerp(RoughOut, min(1.0, RoughOut + .035 + .12 * loss), grp * (1.0 - wetAll) * (1.0 - sheer));
}
// docs/lee-topside-patch/: Lumen's screen traces run before the water is drawn, so a reflection pointing steeply down found
// the hull under it (a dark patch on a heeled boat's lee topsides). Past 15 deg below the horizon the lobe is rough enough
// that Lumen takes its radiance cache, and the gloss lobe fades. Above it the trace finds no water and returns the sky,
// so the reflection is dimmed to what the water would show there, its own Fresnel at that grazing angle (F0 and F90).
// The water approximation is for paint. Applying its Fresnel to metal
// multiplied the conductor reflectance by as little as 0.06 on lower faces.
float guardS = guard * (1.0 - sheer) * (1.0 - metalOut);
RoughOut = lerp(RoughOut, max(RoughOut, 0.45), guardS);
CoatOut *= saturate(1.0 - 1.25 * guardS) * (1.0 - cornerK);
RoughOut = lerp(RoughOut, max(RoughOut, 0.55), cornerK);
float3 waterRay = rvw;
float waterSkin = grp * side * (1.0 - ox) * saturate(DetailOn);
// INSERT_WATER_RETURN
F90Out = lerp(1.0, fw + 0.04, saturate(belowHorizon * 8.0) * (1.0 - metalOut));
F0Out *= F90Out;
#if !RAYHITGROUPSHADER && !defined(LUMEN_CARD_CAPTURE)
// Broaden the lobe when a pixel covers a substantial arc of a thin tube.
// The full polish survives on resolved rims and flat machined faces.
float3 spread = fwidth(n);
float variance = min(0.012, dot(spread, spread) * 0.045);
RoughOut = lerp(RoughOut, sqrt(sqrt(pow(RoughOut, 4.0) + variance)), metalOut);
// Broaden only the unresolved part of the rolled edge. This avoids a
// one-pixel mirror highlight popping on and off while the boat rolls.
FinishOut = lerp(FinishOut, sqrt(sqrt(pow(FinishOut, 4.0) + min(.00085, .10 * variance))), grp);
#endif

return normalize(n - grad);
"""


MPC_BOAT_PARAMS = (("WaterZ", 0.0), ("WetBand", 6.0), ("DeckWet", 0.0), ("SprayWet", 0.0),   # spray hull: 0..1 after spray and slams
                   ("Rain", 0.0), ("Puddle", 0.0),   # rain deck
                   ("Detail", 0.0),   # boat fidelity 1: 1 = the close-up detail maps (High and Ultra; the pawn sets it)
                   ("Wash", 0.0), ("WashSide", 0.0))   # storm look 2: green water over the deck (FGreenWater)


def collection():
    path = "/Game/Boats/MPC_Boat"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        mpc = unreal.load_asset(path)
    else:
        mpc = ASSETS.create_asset("MPC_Boat", "/Game/Boats", unreal.MaterialParameterCollection, unreal.MaterialParameterCollectionFactoryNew())
    # Missing parameters are appended (an older collection keeps its own, in their order).
    params = list(mpc.get_editor_property("scalar_parameters"))
    have = {str(p.get_editor_property("parameter_name")) for p in params}
    if all(name in have for name, _ in MPC_BOAT_PARAMS):
        return mpc
    for name, default in MPC_BOAT_PARAMS:
        if name in have:
            continue
        p = unreal.CollectionScalarParameter()
        p.set_editor_property("parameter_name", name)
        p.set_editor_property("default_value", default)
        params.append(p)
    mpc.set_editor_property("scalar_parameters", params)
    unreal.EditorAssetLibrary.save_loaded_asset(mpc)
    return mpc


# Boat fidelity 1: the close-up detail maps M_BoatSurface reads (custom node pin, asset in /Game/Boats/Detail).
BOAT_DETAIL_MAPS = (("TGelcoatN", "T_Detail_Gelcoat_N"), ("TGelcoatM", "T_Detail_Gelcoat_M"), ("TNonSkidN", "T_Detail_NonSkid_N"),
                    ("TNonSkidM", "T_Detail_NonSkid_M"), ("TMetalN", "T_Detail_Metal_N"), ("TMetalM", "T_Detail_Metal_M"),
                    ("TWoodN", "T_Detail_WoodVarnish_N"), ("TWoodM", "T_Detail_WoodVarnish_M"), ("TTeakN", "T_Detail_TeakWeathered_N"),
                    ("TTeakM", "T_Detail_TeakWeathered_M"), ("TRubberN", "T_Detail_Rubber_N"), ("TBraidN", "T_Detail_Braid_N"),
                    ("TSailclothN", "T_Detail_Sailcloth_N"), ("TCanvasN", "T_Detail_Canvas_N"))
# J-Class 15: a slot's own detail pair (kinds 16 and 17), texture parameters the slot's instance sets (BOAT_OWN_MAPS), so
# M_BoatSurface itself references only stand-ins and no other boat loads them (Medium's boat texture budget).
BOAT_OWN_PINS = (("TOwnN", "OwnDetailN"), ("TOwnM", "OwnDetailM"))
# Each J-Class slot's own maps (Inputs/jclass-detail, made by Tools/shipkit/jclass/textures.py; imported to /Game/Boats/Detail
# by import_boat_detail.py).
BOAT_OWN_MAPS = {"CastBronze": ("T_JClass_CastBronze_N", "T_JClass_CastBronze_M"), "Manila": ("T_JClass_Manila_N", "T_JClass_Manila_M")}
# J-Class 15: a laid deck's numbers (BOAT_CODE kind 18; vector parameters, defaults Bluebonnet's). LaidA (plank pitch, seam,
# plank length, half the king plank), LaidB (covering board, after margin, nib, starboard's butt shift in lengths), LaidC
# (king plank's scarf, covering board's scarf, scarf run), LaidD (the after margin's mitre a, b), LaidE (the butts' stagger
# over four planks, in lengths), LaidCaulk (the seams' colour, linear).
BOAT_LAID_PARAMS = (("LaidA", (0.057, 0.006, 7.3, 0.165)), ("LaidB", (0.3, 0.28, 0.5, 0.125)), ("LaidC", (9.1, 6.1, 0.45, 0.0)),
                    ("LaidD", (0.0, 0.0, 0.0, 0.0)), ("LaidE", (0.0, 0.5, 0.25, 0.75)), ("LaidCaulk", (0.007, 0.006, 0.005, 1.0)))
# Each laid-deck slot: its deck's planking (the build's json) and the game json whose laid_deck.mitre the export checks
# against the build (Tools/shipkit/jclass/export_game.py).
BOAT_LAID = {"LaidTeak": ("Tools/shipkit/jclass/deck_bluebonnet.json", "Tools/shipkit/jclass/game_bluebonnet.json")}


def srgb_to_linear(c):
    c = c / 255.0
    return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4


def laid_values(slot):
    """A laid-deck slot's LaidA..LaidE and LaidCaulk, from its deck's json (deck.py's planking) and its game json's mitre."""
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    deck_json, game_json = BOAT_LAID[slot]
    dk = json.load(open(os.path.join(root, deck_json)))
    pl = dk["deck"]["planking"]
    mitre = json.load(open(os.path.join(root, game_json)))["laid_deck"]["mitre"]
    st = list(pl["butt_stagger"])
    if len(st) != 4:
        raise RuntimeError(f"{slot}: BOAT_CODE's laid deck takes a stagger over four planks, {deck_json} has {len(st)}")
    caulk = [srgb_to_linear(v) for v in dk["colours"]["Caulking"]]
    return {"LaidA": (pl["pitch"], pl["seam"], pl["plank_length"], pl["king_plank"] / 2),
            "LaidB": (pl["covering_board"], pl["after_margin"], pl["nib"], pl["starboard_shift"]),
            "LaidC": (pl["king_scarf"], pl["covering_scarf"], pl["scarf_run"], 0.0),
            "LaidD": (mitre[0], mitre[1], 0.0, 0.0), "LaidE": tuple(st), "LaidCaulk": (*caulk, 1.0)}


def masks_default():
    """A tiny mid-grey masks texture (TC_Masks, linear): the stand-in for a masks texture parameter (the J-Class slots' own maps)."""
    path = f"{BOAT_FOLDER}/T_MaskGrey"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        return unreal.load_asset(path)
    import os, struct, tempfile, zlib
    raw = b"".join(b"\x00" + b"\x80\x80\x80" * 4 for _ in range(4))
    def chunk(t, d):
        return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 4, 4, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b"")
    file = os.path.join(tempfile.gettempdir(), "T_MaskGrey.png")
    open(file, "wb").write(png)
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", file)
    task.set_editor_property("destination_path", BOAT_FOLDER)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", False)
    ASSETS.import_asset_tasks([task])
    tex = unreal.load_asset(path)
    tex.set_editor_property("srgb", False)
    tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
    unreal.EditorAssetLibrary.save_loaded_asset(tex)
    return tex


FLEET_FINISH = r"""
// Part-space projections leave pack indices, caulk seams and livery UVs intact.
// FleetDeck binds a visibility map only to the rigid shell it was baked from.
FleetAO = 1.0;
float mappedDeck = 0.0;
[branch] if (fleetActive)
{
    SamplerState fsmp = View.MaterialTextureBilinearWrapedSampler;
    float nearK = 1.0 - smoothstep(240.0, 780.0, Depth);
    float soil = age < 0.0 ? 0.48f : dirtK;
    if (surf == 6 || surf == 7)
    {
        // Turn the photograph with the builder's grain axis. The J-Class
        // plank offsets keep adjacent boards from sharing the same knots.
        float3 gn = gAxis == 0 ? hwAn.xyz : (gAxis == 1 ? hwAn.zxy : hwAn.yxz);
        float2 board = gn.z >= gn.y ? g.xy : g.xz;
        if (gn.x > max(gn.y, gn.z)) board = g.yz;
        if (Surface > 17.5) board = 100.0 * (LUV2 + ldOfs);
        float3 scan = Texture2DSample(FTeak, fsmp, board / float2(115,48)).rgb;
        float fibre = clamp((scan.g - 0.225) * 6.4, -0.70, 0.60);
        float timber = (1.0 - ldSeen) * (1.0 - smoothstep(0.38, 0.70, C.b));
        col *= lerp(float3(1,1,1), (1.0 + fibre) * float3(1.035,0.86,0.72), timber);
        float gloss = surf == 6 ? saturate(Coat) * (1.0 - woodFail) : 0.0f;
        rough = lerp(rough, saturate(0.53 - 0.34 * gloss - 0.15 * fibre + 0.13 * soil), timber * 0.8);
        coat = max(coat, gloss * (0.98 - 0.12 * soil));
    }
    else if (surf == 3 || surf == 4 || surf == 13)
    {
        float haze = clamp((Texture2DSample(FMetal, fsmp, hwP / float2(19,9)).r - 0.126) * 5.0, -0.42, 0.75) * nearK;
        float rim = 0.0;
#if !RAYHITGROUPSHADER && !defined(LUMEN_CARD_CAPTURE)
        rim = smoothstep(0.9, 3.5, length(fwidth(n)) / max(length(fwidth(LP)), 0.01)) * nearK;
#endif
        if (surf == 13)
        {
            col = col * float3(1.1,1.28,1.55) + (0.009 + 0.04 * rim + 0.026 * haze) * soil;
            rough = clamp(0.32 + haze * 0.32 - 0.16 * rim + 0.09 * soil, 0.18, 0.65);
        }
        else
        {
            rough = clamp((surf == 3 ? 0.105f : 0.215f) + 0.30 * haze + 0.06 * soil - 0.095 * rim + 0.14 * cav + 0.18 * metChalk, 0.075, 0.61);
            col *= (1.0 - 0.34 * haze) * float3(0.98,1.02,1.07);
        }
    }
    else if (surf == 14)
    {
        // Woven hiking wings and trampolines: sky glances off the crowns
        // of the threads. Filter the open mesh out at subpixel spacing.
        float meshFade = 0.0;
        float2 weave = hwP / 0.78;
#if !RAYHITGROUPSHADER && !defined(LUMEN_CARD_CAPTURE)
        meshFade = 1.0 - smoothstep(0.25,0.65,max(fwidth(weave.x), fwidth(weave.y)));
#endif
        float2 strands = 0.5 + 0.5 * cos(6.283185 * weave);
        float yarn = max(strands.x, strands.y);
        float grazing = pow(1.0 - saturate(abs(dot(n,V))), 2.0);
        col *= (1.0 + 0.85 * meshFade * (yarn - 0.70)) * float3(1.05,1.14,1.27);
        col += float3(0.010,0.015,0.024) * (0.35 + grazing) * (0.55 + vn);
        rough = saturate(rough - 0.21 * grazing - 0.13 * meshFade * yarn);
    }
    else if ((surf == 1 || surf == 2) && PaintWear < 0.5)
    {
        float spots = smoothstep(0.10, 0.53, Texture2DSample(FSpots, fsmp, hwP / 52.0).r) * nearK;
        float deposit = spots * soil;
        // Keep dried spray mostly in the highlights. In recessed tread
        // it binds more dirt. Keep the original wear on neglected decks.
        if (surf == 2) col = lerp(col, C.rgb, 0.38 * (1.0 - soil * soil) * (1.0 - cav));
        col *= 1.0 - deposit * float3(0.33,0.36,0.39) * saturate(0.22 + 0.20 * up + 0.5 * cav);
        float polish = gel * (1.0 - 0.65 * soil);
        rough = saturate(lerp(rough, 0.14, polish) + 0.23 * deposit);
        coat = max(coat, polish) * (1.0 - 0.5 * deposit);
    }

    float openSky = 1.0;
    [branch] if (DetailOn > 0.5 && DeckSpan > 0.0 && Depth < 1400.0)
    {
        float2 deckUV = 0.5 + LP.xy * float2(1,2) / max(DeckSpan, 1.0);
        float3 vis = Texture2DSample(DeckMap, fsmp, deckUV).rgb;
        // Reject lower decks and the underside of overhangs. The height
        // tolerance accommodates quantisation of the packed blue channel.
        float dz = abs(vis.b - (0.08 + LP.z / max(200.0, DeckSpan / 7.0)));
        mappedDeck = step(0.08, vis.b) * (1.0 - smoothstep(0.025, 0.065, dz))
                   * smoothstep(0.2,0.85,hwAn.z) * step(0.0, dot(n, V) * dot(n, cross(LX,LY)))
                   * (1.0 - smoothstep(750.0, 1400.0, Depth));
        float2 blocked = (1.0 - vis.rg) * mappedDeck;
        FleetAO = 1.0 - dot(blocked, float2(0.30,0.36));
        col *= 1.0 - min(0.77, dot(blocked, float2(0.60,0.32)));
        openSky -= blocked.y;
    }
#if !RAYHITGROUPSHADER && !defined(LUMEN_CARD_CAPTURE)
    // Local fill follows the current sky and sun. Keep the water-facing
    // topsides, cloth and oxidised finishes on their existing lighting.
    if (DetailOn > 0.5 && IsHull < 0.5 && surf > 0 && surf <= 7 && Metal < 0.5)
    {
        float3 sky = MaterialExpressionSkyLightEnvMapSample(float3(0,0,1), 1.0);
        float skyY = dot(sky, float3(0.2126,0.7152,0.0722));
        float3 tint = clamp((sky + 0.005) / (skyY + 0.005), 0.62, 1.6);
        float skySide = 1.0 - smoothstep(-0.1, 0.65, dot(dot(n,V) < 0.0 ? -n : n, FleetSun));
        float fill = openSky * skyY / (skyY + 0.025);
        col *= lerp(float3(1,1,1), tint, fill * (0.34 + 0.60 * skySide)) * (1.0 + 0.19 * fill * skySide);
    }
#endif
}
"""


def build_fleet_visibility():
    """Import the two visibility radii and projected height as linear masks."""
    folder = os.path.join(REPO_DIR, "Inputs", "boat-detail", "fleet")
    for filename in sorted(os.listdir(folder)):
        if not filename.startswith("T_DeckVisibility_") or not filename.endswith(".png"):
            continue
        tex = scan_texture(filename[:-4], os.path.join(folder, filename), "/Game/Boats/Detail/Fleet", "colour")
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
        tex.set_editor_property("srgb", False)
        tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_VEHICLE)
        unreal.EditorAssetLibrary.save_loaded_asset(tex)


J22_FINISH = r"""
// UV1 is reserved for the pack index. Project in part centimetres so the
// grain runs fore and aft and the finish moves with the helm and the boat.
float3 jn = abs(float3(dot(n, LX), dot(n, LY), dot(n, cross(LX, LY))));
float jTime = age < 0.0 ? 0.46f : timeK;
float jDirt = age < 0.0 ? 0.57f : dirtK;
float jNear = 1.0 - smoothstep(160.0, 600.0, Depth);
SamplerState jsmp = View.MaterialTextureBilinearWrapedSampler;
if (surf == 6 || surf == 7)
{
    bool bare = surf == 7;
    bool ply = !bare && JSlot.x < 0.5;
    float2 face = jn.z >= jn.y ? LP.xy : LP.xz;
    if (jn.x > max(jn.z, jn.y)) face = LP.yz;
    float2 uvWood = face / (ply ? float2(96, 65) : float2(112, 36)) + float2(0.73, 0.48);
    float3 teakSample = Texture2DSample(JTeak, jsmp, uvWood).rgb;
    // Linear reflectance relative to the mean of the scan. Use the same
    // pores in the varnish gloss and in the wood under it.
    float fibre = clamp((teakSample.g - 0.225) * 6.4, -0.70, 0.60);
    float3 timber = C.rgb * (1.0 + fibre) * (bare ? float3(0.78, 0.76, 0.74) : float3(0.70, 0.69, 0.72));
    if (ply)
    {
        float gap = 30.0 - abs(LP.y);
        float margin = min(gap, min(LP.x + 57.0, 7.0 - LP.x));
        // Water sits beside the guides. The rounded perimeter wears pale.
        timber *= 1.0 - 0.48 * jDirt * (1.0 - smoothstep(0.3, 4.2, gap)) * (0.5 + vn);
        timber = lerp(timber, float3(0.42, 0.25, 0.13), jTime * (1.0 - smoothstep(0.0, 0.7, margin)));
        // Alternating veneers under the rounded edge of the sliding cover.
        float endGrain = (1.0 - smoothstep(0.1, 0.65, jn.z)) * (1.0 - smoothstep(55.0, 145.0, Depth));
        timber *= 1.0 + endGrain * (0.16 * sin((LP.z + 0.086 * LP.x) * 14.0) - 0.18);
    }
    // Keep the worn film aligned with the photographed pores.
    float worn = saturate(jDirt * jDirt * (0.5 + vn - 0.45 * fibre));
    float silver = bare ? 0.58f * jDirt : 0.56f * worn;
    timber = lerp(timber, dot(timber, float3(0.3,0.59,0.11)) * float3(1.08,1.02,0.94), silver);
    // Leave the ageing pass in control as the varnish fails.
    col = lerp(timber, col, 0.55 * smoothstep(0.62, 0.98, jDirt));
    rough = saturate((bare ? 0.52f : 0.19f) - 0.13 * fibre + 0.13 * jDirt + 0.28 * worn);
    // The clear lobe carries a sharper reflection than the satin grain.
    coat = bare ? 0.0f : (0.95 - 0.13 * jDirt) * (1.0 - 0.82 * worn);
}
else if (surf == 3 || surf == 4 || surf == 13)
{
    float2 plane = jn.z > max(jn.x, jn.y) ? LP.xy : (jn.x > jn.y ? LP.yz : LP.xz);
    float finish = Texture2DSample(JMetal, jsmp, plane / float2(19, 9)).r;
    float haze = clamp((finish - 0.126) * 5.0, -0.42, 0.75) * jNear;
    float edge = 0.0;
#if !RAYHITGROUPSHADER && !defined(LUMEN_CARD_CAPTURE)
    edge = smoothstep(0.9, 3.5, length(fwidth(n)) / max(length(fwidth(LP)), 0.01)) * jNear;
#endif
    // Plain-top winch at the cabin's aft corner. A raking grip on the
    // 60 mm barrel, with smooth flared shoulders and a black top flange.
    float2 hub = LP.xy - float2(-43.0, sign(LP.y) * 58.0);
    float radius = length(hub);
    float winch = step(80.0, LP.z) * (1.0 - smoothstep(4.5, 5.0, radius));
    if (surf == 13)
    {
        // Black composite mouldings develop a satin grey on the high spots.
        col = col * float3(1.1,1.28,1.55) + (0.009 + 0.04 * edge + 0.026 * haze) * jTime;
        rough = clamp(0.32 + haze * 0.32 - 0.16 * edge + 0.09 * jDirt, 0.18, 0.65);
    }
    else
    {
        // Stainless socket and polished rails, satin aluminium drum.
        rough = clamp((surf == 3 ? 0.105f : 0.215f) + 0.30 * haze + 0.06 * jDirt - 0.095 * edge + 0.14 * cav, 0.075, 0.61);
        col *= (1.0 - 0.34 * haze) * float3(0.98,1.02,1.07);
        col = lerp(col, float3(0.82,0.84,0.86), edge * (0.24 + 0.4 * jTime));
        // A little diffuse scatter from the brushed oxide on the drum.
        metalOut *= 1.0 - 0.17 * winch;
    }
    if (winch > 0.0 && radius > 1.8 && radius < 3.25)
    {
        float grip = 1.0 - smoothstep(0.12, 0.48, jn.z);
        float gripDetail = 1.0 - smoothstep(50.0, 135.0, Depth);
        float angle = atan2(hub.y, hub.x) * 48.0 - 2.2 * LP.z;
        float rib = lerp(0.4, smoothstep(-0.4, 0.95, cos(angle)), gripDetail);
        float3 tangent = (LY * hub.x - LX * hub.y) / radius;
        grad += tangent * (0.24 * sin(angle) * grip * gripDetail);
        col = lerp(col, float3(0.038, 0.047, 0.056) * (0.68 + 0.66 * rib + haze), grip);
        rough = lerp(rough, 0.49 - 0.24 * rib + 0.15 * haze, grip);
        metalOut = lerp(metalOut, 0.36, grip);
    }
}
"""


def build_j22_fittings():
    """Import shared scans and build the hero's dedicated fittings shader."""
    folder = "/Game/Boats/J22Hero/Textures"
    maps = {}
    for key in ("Teak", "Metal", "Spots"):
        name = "T_J22H_" + key
        src = os.path.join(REPO_DIR, "Inputs", "j22-hero", "finishes", name + ".jpg")
        tex = scan_texture(name, src, folder, "colour" if key == "Teak" else "rough")
        tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_VEHICLE)
        unreal.EditorAssetLibrary.save_loaded_asset(tex)
        if key != "Spots":   # spots are sampled on the moulded surfaces in import_j22_hero.py
            maps["J" + key] = tex
    build_boat_surface("M_J22Fittings", False, packed=True, finishes=maps)


# Packed static rigging shares the live braid maps and the colourway LUT.
# Pack V = 2 + look (or 1 - that after an FBX flip). Legacy rope is 0 or 1.
ROPE_INPUTS = ("CoverUV", "CoverPack", "BraidN", "BraidM", "Lut")


def packed_rope_code():
    # (cover.hlsl wears the rope by Age and Care: here the boat's own pins)
    with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Tools", "rope", "cover.hlsl"), encoding="utf-8") as file:
        cover = file.read()
    code = r"""
[branch] if (surf == 9 && abs(CoverPack.y-.5) > 1.0)
{
    float look = round(abs(CoverPack.y-.5)-1.5);
    float2 UV = CoverUV;
    float Fade = .4, Dirt = .5, Rough;
    float3 NormalOut;
    float2 xyCover = Texture2DSample(BraidN, BraidNSampler, UV).xy*2.0-1.0;
    float3 NM = float3(xyCover,sqrt(saturate(1.0-dot(xyCover,xyCover))));
""" + cover + r"""
    AlbedoOut = c * (1.0-.24*wetAll);
    F0Out = float3(.04,.04,.04);
    F90Out = 1.0;
#if defined(FLEET_SURFACE)
    FleetAO = 1.0;
#endif
    RoughOut = Rough * (1.0-.38*wetAll);
    CoatOut = .14*wetAll;
    return normalize(TransformTangentVectorToWorld(Parameters.TangentToWorld,NormalOut));
}
"""
    return code


def connect_packed_rope(mat, c):
    for index, pin in enumerate(ROPE_INPUTS[:2]):
        connect(node(mat, unreal.MaterialExpressionTextureCoordinate, -1900, 1760+90*index, coordinate_index=index), "", c, pin)
    for i, (pin, name, kind) in enumerate((
            ("BraidN", "T_Rope_Braid24_N", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL),
            ("BraidM", "T_Rope_Braid24_M", unreal.MaterialSamplerType.SAMPLERTYPE_MASKS),
            ("Lut", "T_RopeColourways", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR))):
        path = "/Game/Boats/Rope/" + name
        if unreal.EditorAssetLibrary.does_asset_exist(path):
            tex = unreal.load_asset(path)
        else:
            # First bootstrap runs before import_boat_detail.py.
            tex = unreal.load_asset("/Engine/EngineResources/Black")
            kind = unreal.MaterialSamplerType.SAMPLERTYPE_COLOR
        source = node(mat, unreal.MaterialExpressionTextureObject, -1900, 1940+100*i, texture=tex, sampler_type=kind)
        connect(source, "", c, pin)


def build_boat_surface(name, bend, packed=False, finishes=None):
    """M_BoatSurface / M_BoatMast: one lit surface for every part of a boat model, set by material instances;
    the mast's variant bends fore and aft (BendCm at mid-height, a half-sine over BendHeightCm). M_BoatPacked
    (pc/boat-slots) is the same surface with each face's values picked from its pack's entries by UV1.x."""
    path = f"{BOAT_FOLDER}/{name}"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    mat = ASSETS.create_asset(name, BOAT_FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("used_with_skeletal_mesh", True)  # the crew (Visual V3) wear these materials too
    mat.set_editor_property("used_with_instanced_static_meshes", True)  # the boats berthed in the marina (Visual V6)
    mat.set_editor_property("used_with_nanite", True)  # the Nanite boat models (the J/22 hero, the fleet, the berthed boats)
    # Two-sided (Visual V7): the generated cockpits, cabins, dodgers and nets are open shells whose faces aren't all
    # wound outward; culled, a cockpit sole showed the water under the boat. The hull's outside never shows its back.
    mat.set_editor_property("two_sided", True)
    mpc = collection()
    color = vector(mat, "Color", (0.85, 0.85, 0.82, 1), -1400, -200)
    rough = scalar(mat, "Roughness", 0.35, -1400, -50)
    metal = scalar(mat, "Metallic", 0.0, -1400, 50)
    coat = scalar(mat, "ClearCoat", 1.0, -1400, 150)
    coat_r = scalar(mat, "ClearCoatRoughness", 0.05, -1400, 250)
    nonskid = scalar(mat, "NonSkid", 0.0, -1400, 350)
    porosity = scalar(mat, "Porosity", 0.15, -1400, 450)
    grain = scalar(mat, "Grain", 0.0, -1600, 450)
    # E1 (docs/environment-1): the seeded age and care, by name; bound to per-instance custom data when E1 lands.
    age = scalar(mat, "Age", -1.0, -1600, 550)
    care = scalar(mat, "Care", 0.5, -1600, 650)
    lp = node(mat, unreal.MaterialExpressionLocalPosition, -1400, 550)
    wp = node(mat, unreal.MaterialExpressionWorldPosition, -1400, 650)
    nrm = node(mat, unreal.MaterialExpressionVertexNormalWS, -1400, 750)
    axes = []
    for i, (vx, vy) in enumerate(((1.0, 0.0), (0.0, 1.0))):
        c = node(mat, unreal.MaterialExpressionConstant3Vector, -1600, 850 + i * 120, constant=unreal.LinearColor(vx, vy, 0.0, 0.0))
        t = node(mat, unreal.MaterialExpressionTransform, -1400, 850 + i * 120)
        t.set_editor_property("transform_source_type", unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL)
        t.set_editor_property("transform_type", unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
        connect(c, "", t, "")
        axes.append(t)
    params = {}
    for i, pname in enumerate(("WaterZ", "WetBand", "DeckWet", "Detail", "SprayWet", "Rain", "Puddle", "Wash", "WashSide")):
        cp = node(mat, unreal.MaterialExpressionCollectionParameter, -1400, 1100 + i * 100)
        cp.set_editor_property("collection", mpc)
        cp.set_editor_property("parameter_name", pname)
        params[pname] = cp
    # Boat fidelity 1: the part's kind in the shared library (BOAT_CODE), the detail maps' grain up the part (masts), the
    # camera distance, and the detail maps themselves (scripts/import_boat_detail.py; engine stand-ins before it has run).
    surface = scalar(mat, "Surface", 0.0, -1600, 750)
    grain_up = scalar(mat, "GrainUp", 1.0 if bend else 0.0, -1600, 850)
    # Frigate: the figure's scale (1: a small boat's centimetre rings, gone past 2 m; her timbers are seen from 2 to 6 m,
    # so import_frigate.py sets 3).
    grain_scale = scalar(mat, "GrainScale", 1.0, -1600, 900)
    # Frigate polish: her paint's wear (BOAT_CODE; 0 on every other boat, import_frigate.py sets 1 on her painted slots).
    paint_wear = scalar(mat, "PaintWear", 0.0, -1600, 925)
    depth = node(mat, unreal.MaterialExpressionPixelDepth, -1600, 950)
    detail_tex = {}
    for i, (pin, asset) in enumerate(BOAT_DETAIL_MAPS):
        # Deck packs can override the weathered mask with a laid teak sheet (the Veyrholm 69's, MI_Boat_HR69Deck).
        if packed and not finishes and pin == "TTeakM":
            t = node(mat, unreal.MaterialExpressionTextureObjectParameter, -1900, 200 + i * 90)
            t.set_editor_property("parameter_name", "TeakSheet")
        else:
            t = node(mat, unreal.MaterialExpressionTextureObject, -1900, 200 + i * 90)
        tex = unreal.load_asset(f"/Game/Boats/Detail/{asset}") if unreal.EditorAssetLibrary.does_asset_exist(f"/Game/Boats/Detail/{asset}") else None
        if tex is None:
            unreal.log_warning(f"{name}: no /Game/Boats/Detail/{asset} yet (run import_boat_detail.py, then build_boat_library)")
            tex = unreal.load_asset("/Engine/EngineMaterials/DefaultNormal" if asset.endswith("_N") else "/Engine/EngineResources/Black")
        t.set_editor_property("texture", tex)
        stype = unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL if asset.endswith("_N") else unreal.MaterialSamplerType.SAMPLERTYPE_MASKS
        fallback = not tex.get_path_name().startswith("/Game/") and not asset.endswith("_N")
        t.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR if fallback else stype)
        detail_tex[pin] = t
    # J-Class 15: the slot's own pair (kinds 16 and 17), stand-ins here; MI_Boat_<slot> sets them (BOAT_OWN_MAPS).
    for i, (pin, pname) in enumerate(BOAT_OWN_PINS):
        normal = pname.endswith("N")
        t = node(mat, unreal.MaterialExpressionTextureObjectParameter, -2100, 200 + i * 90, parameter_name=pname,
                 texture=unreal.load_asset("/Engine/EngineMaterials/DefaultNormal") if normal else masks_default(),
                 sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL if normal else unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
        detail_tex[pin] = t
    F3, F1 = unreal.CustomMaterialOutputType.CMOT_FLOAT3, unreal.CustomMaterialOutputType.CMOT_FLOAT1
    # The surface's per-slot values: a material instance's parameters, or in a pack the face's entry.
    hull = scalar(mat, "IsHull", 0.0, -1400, 1550)
    ins = {"C": (color, "RGBA"), "R": (rough, ""), "Metal": (metal, ""), "Coat": (coat, ""), "NonSkid": (nonskid, ""), "Porosity": (porosity, ""),
           "Grain": (grain, ""), "Surface": (surface, ""), "IsHull": (hull, "")}
    if packed:
        sel = custom(mat, PACK_SELECT_CODE, ["PackUV"] + [f"P{k}{s}" for k in range(PACK_SIZE) for s in "CAB"], unreal.CustomMaterialOutputType.CMOT_FLOAT4,
                     -1150, -400, extra_outputs=[(f"o{p}", F1) for p in PACK_OUTS])
        pack_uv = node(mat, unreal.MaterialExpressionTextureCoordinate, -1400, -500, coordinate_index=1)
        connect(pack_uv, "", sel, "PackUV")
        for k in range(PACK_SIZE):
            for j, s in enumerate("CAB"):
                connect(vector(mat, f"P{k}{s}", (0, 0, 0, 1), -2200 - 200 * j, -900 + 70 * k), "RGBA", sel, f"P{k}{s}")
        ins["C"] = (sel, "")
        ins.update({p: (sel, f"o{p}") for p in PACK_OUTS})
    finish_inputs = {}
    if finishes:
        finish_inputs["JSlot"] = pack_uv
        for i, (pin, tex) in enumerate(finishes.items()):
            kind = unreal.MaterialSamplerType.SAMPLERTYPE_COLOR if pin == "JTeak" else unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE
            finish_inputs[pin] = node(mat, unreal.MaterialExpressionTextureObject, -2400, 500 + i * 140, texture=tex, sampler_type=kind)
    else:
        for i, key in enumerate(("Teak", "Metal", "Spots")):
            tex = unreal.load_asset("/Game/Boats/J22Hero/Textures/T_J22H_" + key)
            kind = unreal.MaterialSamplerType.SAMPLERTYPE_COLOR if key == "Teak" else unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE
            finish_inputs["F" + key] = node(mat, unreal.MaterialExpressionTextureObject, -2400, 500 + i * 140, texture=tex, sampler_type=kind)
        finish_inputs["DeckMap"] = node(mat, unreal.MaterialExpressionTextureObjectParameter, -2400, 950,
                                        parameter_name="DeckVisibilityMap", texture=masks_default(), sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
        finish_inputs["DeckSpan"] = scalar(mat, "DeckSpanCm", 0.0, -2400, 1100)
        finish_inputs["FleetSun"] = node(mat, unreal.MaterialExpressionSkyAtmosphereLightDirection, -2400, 1220)
    code = BOAT_CODE.replace("// INSERT_WATER_RETURN", WATER_RETURN).replace("// INSERT_PANE", PANE_FINISH).replace("// @BOAT_FINISH@", J22_FINISH if finishes else FLEET_FINISH)
    rope = packed and not finishes   # packed static rigging (ropework.py) on the fleet's packs
    code = code.replace("// INSERT_PACKED_ROPE", packed_rope_code() if rope else "")
    if finishes:
        code = "#define J22_FITTINGS 1\n" + code + "\n#undef J22_FITTINGS\n"
    else:
        code = "#define FLEET_SURFACE 1\n" + code + "\n#undef FLEET_SURFACE\n"
    c = custom(mat, BOAT_HASH_HLSL + code, ["C", "R", "Metal", "Coat", "NonSkid", "Porosity", "Grain", "Age", "Care", "LP", "WP", "N", "LX", "LY", "WaterZ", "WetBand", "DeckWet",
                                "Wear", "IsHull", "WearScale"] + [f"CD{k}" for k in list(range(7)) + list(range(10, 16))]
               + ["Surface", "GrainUp", "Depth", "DetailOn", "V", "SprayWet", "Rain", "Puddle", "Time", "GDF", "Wash", "WashSide"] + [pin for pin, _ in BOAT_DETAIL_MAPS]
               + [pin for pin, _ in BOAT_OWN_PINS] + ["PUV", "LUV2", "LUV3"] + [pin for pin, _ in BOAT_LAID_PARAMS]
               + ["NameTex", "NameRect", "NameColour", "NameSpan", "VC", "GrainScale", "PaintWear"] + list(finish_inputs)
               + (list(ROPE_INPUTS) if rope else []) + ["FilmR", "SeaWind", "SteelHull"],
               F3, -900, 200, extra_outputs=[("AlbedoOut", F3), ("F0Out", F3), ("RoughOut", F1), ("CoatOut", F1), ("F90Out", F1), ("FinishOut", F1)]
               + ([] if finishes else [("FleetAO", F1)]))
    view = node(mat, unreal.MaterialExpressionCameraVectorWS, -1600, 1050)
    # Frigate: the grain's axis from the mesh's Grain colour attribute (white, the default without one, keeps the part's X).
    connect(node(mat, unreal.MaterialExpressionVertexColor, -1600, 1250), "", c, "VC")
    # Gelcoat (docs/gelcoat): BOAT_CODE samples the global distance field itself for the corner grime (within 8 m,
    # docs/gelcoat-cost); this node, wired into an unused pin, is what makes the material include it.
    connect(node(mat, unreal.MaterialExpressionDistanceToNearestSurface, -1550, 1300), "", c, "GDF")
    for src, pin in ((grain_up, "GrainUp"), (grain_scale, "GrainScale"), (paint_wear, "PaintWear"), (depth, "Depth"), (params["Detail"], "DetailOn"), (view, "V"), (params["SprayWet"], "SprayWet"),
                     (params["Rain"], "Rain"), (params["Puddle"], "Puddle"), (node(mat, unreal.MaterialExpressionTime, -1600, 1150), "Time"),
                     (params["Wash"], "Wash"), (params["WashSide"], "WashSide")):
        connect(src, "", c, pin)
    if rope:
        connect_packed_rope(mat, c)
    for pin, t in {**detail_tex, **finish_inputs}.items():
        connect(t, "", c, pin)
    # J-Class 15: a laid deck (kind 18) reads UV1-3 (the deck's own maps, export_game.py) behind the LaidDeck static switch,
    # so every other instance compiles without the extra interpolators; LaidA..LaidE and LaidCaulk are its numbers.
    for i, (pin, index) in enumerate((("PUV", 1), ("LUV2", 2), ("LUV3", 3))):
        sw = node(mat, unreal.MaterialExpressionStaticSwitchParameter, -1700, 2500 + 120 * i, parameter_name="LaidDeck", default_value=False)
        connect(node(mat, unreal.MaterialExpressionTextureCoordinate, -1950, 2480 + 120 * i, coordinate_index=index), "", sw, "True")
        connect(node(mat, unreal.MaterialExpressionConstant2Vector, -1950, 2540 + 120 * i), "", sw, "False")
        connect(sw, "", c, pin)
    for i, (pin, default) in enumerate(BOAT_LAID_PARAMS):
        connect(vector(mat, pin, default, -1700, 2900 + 90 * i), "RGBA", c, pin)
    # Name on the hull (docs/skins, HullName.h): the lettering's texture (the pawn's; the default is only there so the
    # material compiles), its place, its colour (alpha 0: none) and the sides' reach. The material already samples 16
    # textures, so the name takes the shared clamp sampler.
    name_tex = node(mat, unreal.MaterialExpressionTextureObjectParameter, -2100, 400, parameter_name="NameTex",
                    texture=unreal.load_asset("/Engine/EngineResources/Black"), sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    name_tex.set_editor_property("sampler_source", unreal.SamplerSourceMode.SSM_CLAMP_WORLD_GROUP_SETTINGS)
    connect(name_tex, "", c, "NameTex")
    for i, (pin, default) in enumerate((("NameRect", (0, 0, 1, 1)), ("NameColour", (0, 0, 0, 0)), ("NameSpan", (0, 1.0e6, 0, 0)))):
        connect(vector(mat, pin, default, -2100, 480 + 80 * i), "RGBA", c, pin)
    # Graphics G3: per-boat livery and wear (BoatLivery.h).
    connect(vector(mat, "Wear", (0, 0, 0, 0), -1400, 1450), "RGBA", c, "Wear")
    connect(scalar(mat, "WearScale", 1.0, -1400, 1530), "", c, "WearScale")   # #405: the wear noise's size per class
    for k in list(range(7)) + list(range(10, 16)):   # E1's seed: 10 age, 11 care, 12 sun, 13 wet, 14 site, 15 variant (FWearSeed, docs/environment-1)
        cd = node(mat, unreal.MaterialExpressionPerInstanceCustomData, -1400, 1650 + 60 * k)
        cd.set_editor_property("data_index", k)
        cd.set_editor_property("const_default_value", -1.0)
        connect(cd, "", c, f"CD{k}")
    for pin, (src, out) in ins.items():
        connect(src, out, c, pin)
    for src, pin in ((age, "Age"), (care, "Care"), (lp, "LP"), (wp, "WP"), (nrm, "N"), (axes[0], "LX"), (axes[1], "LY"), (params["WaterZ"], "WaterZ"),
                     (params["WetBand"], "WetBand"), (params["DeckWet"], "DeckWet")):
        connect(src, "", c, pin)
    # Substrate slab: the gelcoat's clear coat (and a wet film) as the slab's second, glossier specular lobe.
    slab = node(mat, unreal.MaterialExpressionSubstrateSlabBSDF, -400, 200)
    connect(c, "AlbedoOut", slab, "Diffuse Albedo")
    connect(c, "F0Out", slab, "F0")
    connect(c, "F90Out", slab, "F90")
    connect(c, "RoughOut", slab, "Roughness")
    if not finishes:
        MEL.connect_material_property(c, "FleetAO", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    # Substrate's slab takes a tangent-space normal: the custom node works in world space, so transform it.
    to_tangent = node(mat, unreal.MaterialExpressionTransform, -600, 400)
    to_tangent.set_editor_property("transform_source_type", unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD)
    to_tangent.set_editor_property("transform_type", unreal.MaterialVectorCoordTransform.TRANSFORM_TANGENT)
    connect(c, "", to_tangent, "")
    connect(to_tangent, "", slab, "Normal")
    wind = node(mat, unreal.MaterialExpressionCollectionParameter, -1600, 1450)
    wind.set_editor_property("collection", world_collection())
    wind.set_editor_property("parameter_name", "Wind")
    connect(wind, "", c, "SeaWind")
    connect(scalar(mat, "SteelHull", 0., -1600, 1540), "", c, "SteelHull")
    connect(coat_r, "", c, "FilmR")
    connect(c, "FinishOut", slab, "Second Roughness")
    connect(c, "CoatOut", slab, "Second Roughness Weight")
    MEL.connect_material_property(slab, "", unreal.MaterialProperty.MP_FRONT_MATERIAL)
    if bend:
        b = scalar(mat, "BendCm", 0.0, -900, 600)
        hgt = scalar(mat, "BendHeightCm", 800.0, -900, 700)
        code = "float t = saturate(LP.z / max(Hgt, 1.0)); return LX * (Bend * sin(3.14159265 * t) - 0.35 * Bend * t * t);"
        w = custom(mat, code, ["LP", "Bend", "Hgt", "LX"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -600, 650)
        connect(lp, "", w, "LP")
        connect(b, "", w, "Bend")
        connect(hgt, "", w, "Hgt")
        connect(axes[0], "", w, "LX")
        MEL.connect_material_property(w, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    return mat


# The boat material library: slot name -> (parent, colour, roughness, metallic, clear coat, non-skid, porosity).
BOAT_LIBRARY = {
    "Topsides": ("M_BoatSurface", (0.80, 0.80, 0.77), 0.22, 0.0, 1.0, 0.0, 0.10),     # white gelcoat (docs/gelcoat: 0.30 read matte)
    "Deck": ("M_BoatSurface", (0.80, 0.80, 0.76), 0.28, 0.0, 1.0, 0.0, 0.10),
    # Graphics G6: the club J/22s' non-skid is beige, not white (Bean's lesson photos). Texture loop (docs/texloop-nonskid):
    # this is the clean moulding (L0, measured beside a white gelcoat of sRGB 215); Age and Care now work the grime in.
    "NonSkid": ("M_BoatSurface", (0.75, 0.68, 0.56), 0.66, 0.0, 0.0, 1.0, 0.35),  # the raised pattern breaks up any clear-coat gloss: a mirror lobe read as water in shaded cockpits
    "Bootstripe": ("M_BoatSurface", (0.010, 0.018, 0.080), 0.25, 0.0, 1.0, 0.0, 0.05),  # navy gelcoat stripes
    "CoveStripe": ("M_BoatSurface", (0.010, 0.018, 0.080), 0.25, 0.0, 1.0, 0.0, 0.05),
    "Antifouling": ("M_BoatSurface", (0.015, 0.022, 0.050), 0.80, 0.0, 0.0, 0.0, 0.60),  # ablative bottom paint
    "Keel": ("M_BoatSurface", (0.015, 0.022, 0.050), 0.75, 0.0, 0.0, 0.0, 0.60),
    "CabinWindow": ("M_BoatSurface", (0.006, 0.008, 0.010), 0.04, 0.0, 1.0, 0.0, 0.0),  # smoked acrylic
    "Stainless": ("M_BoatSurface", (0.62, 0.62, 0.63), 0.30, 1.0, 0.0, 0.0, 0.0),        # round 12: weathered 316, not chrome
    "Aluminium": ("M_BoatSurface", (0.78, 0.79, 0.81), 0.32, 1.0, 0.0, 0.0, 0.0),        # clear anodized spars
    "BlackPlastic": ("M_BoatSurface", (0.018, 0.018, 0.020), 0.45, 0.0, 0.0, 0.0, 0.05),
    # Texture loop, wood (Tools/texloop/cards/wood.json): new wood's colour; BOAT_CODE ages both (varnish yellows and
    # fails, bare teak silvers) from the boat's Age and Care.
    "Wood": ("M_BoatSurface", (0.330, 0.128, 0.042), 0.20, 0.0, 1.0, 0.0, 0.15),      # varnished ash tiller (the laminations' pale strips)
    "WoodMahogany": ("M_BoatSurface", (0.12, 0.042, 0.018), 0.20, 0.0, 1.0, 0.0, 0.15),  # varnished mahogany: a laminated tiller's dark strips (part loop, Nov 2026)
    "Teak": ("M_BoatSurface", (0.453, 0.234, 0.101), 0.62, 0.0, 0.0, 0.0, 0.5),       # bare teak, new (silvers with age)
    "Graphics": ("M_BoatSurface", (0.45, 0.015, 0.02), 0.28, 0.0, 1.0, 0.0, 0.05),
    "Rubrail": ("M_BoatSurface", (0.03, 0.03, 0.03), 0.5, 0.0, 0.0, 0.0, 0.1),
    # The maxi (Tools/boats/maxi): clear-coated carbon (spars, wheels, pedestals) and the satin carbon of its deck gear.
    "Carbon": ("M_BoatSurface", (0.020, 0.020, 0.022), 0.18, 0.0, 1.0, 0.0, 0.02),
    "CarbonMatte": ("M_BoatSurface", (0.028, 0.028, 0.030), 0.42, 0.0, 0.3, 0.0, 0.05),
    # The crew (Visual V3): foul-weather jacket (recoloured per sailor), PFD, trousers, deck boots, skin, cap, glasses.
    "CrewJacket": ("M_BoatSurface", (0.45, 0.03, 0.03), 0.55, 0.0, 0.2, 0.0, 0.20),
    "CrewPFD": ("M_BoatSurface", (0.02, 0.03, 0.10), 0.60, 0.0, 0.0, 0.0, 0.30),
    "CrewTrousers": ("M_BoatSurface", (0.03, 0.03, 0.035), 0.70, 0.0, 0.0, 0.0, 0.50),
    "CrewBoots": ("M_BoatSurface", (0.55, 0.55, 0.57), 0.50, 0.0, 0.0, 0.0, 0.10),
    "CrewSkin": ("M_BoatSurface", (0.42, 0.28, 0.21), 0.55, 0.0, 0.0, 0.0, 0.10),
    "CrewCap": ("M_BoatSurface", (0.72, 0.72, 0.72), 0.80, 0.0, 0.0, 0.0, 0.40),
    # Graphics G3: the life jacket's webbing and buckles, its reflective patches (glass-bead tape: grey, a broad bright
    # lobe), the cap's brim underside and sweatband.
    "CrewStraps": ("M_BoatSurface", (0.26, 0.27, 0.28), 0.75, 0.0, 0.0, 0.0, 0.45),     # Graphics G6: grey webbing (the club vests)
    "CrewPiping": ("M_BoatSurface", (0.05, 0.28, 0.72), 0.6, 0.0, 0.0, 0.0, 0.3),        # lighter blue nylon piping
    "CrewBuckle": ("M_BoatSurface", (0.012, 0.012, 0.013), 0.38, 0.0, 0.3, 0.0, 0.02),
    "CrewReflective": ("M_BoatSurface", (0.55, 0.56, 0.58), 0.30, 0.0, 0.6, 0.0, 0.05),
    "CrewCapUnder": ("M_BoatSurface", (0.07, 0.09, 0.07), 0.85, 0.0, 0.0, 0.0, 0.40),
    # The polo (cotton pique, recoloured per sailor), its ribbed collar and cuffs, its buttons.
    "CrewPolo": ("M_BoatSurface", (0.05, 0.10, 0.30), 0.88, 0.0, 0.0, 0.0, 0.55),
    "CrewPoloRib": ("M_BoatSurface", (0.05, 0.10, 0.30), 0.80, 0.0, 0.0, 0.0, 0.55),
    "CrewButton": ("M_BoatSurface", (0.75, 0.74, 0.70), 0.30, 0.0, 0.5, 0.0, 0.02),
    "CrewSole": ("M_BoatSurface", (0.80, 0.80, 0.77), 0.70, 0.0, 0.0, 0.0, 0.20),      # white non-marking rubber
    "CrewLace": ("M_BoatSurface", (0.22, 0.13, 0.06), 0.65, 0.0, 0.0, 0.0, 0.40),      # rawhide lace
    "CrewGlasses": ("M_BoatSurface", (0.01, 0.01, 0.012), 0.05, 0.0, 1.0, 0.0, 0.0),
    "CrewHair": ("M_BoatSurface", (0.05, 0.04, 0.03), 0.60, 0.0, 0.0, 0.0, 0.30),
    "SailCover": ("M_BoatSurface", (0.02, 0.05, 0.14), 0.8, 0.0, 0.0, 0.0, 0.6),      # navy acrylic canvas: sail covers, sun strips (V7)
    "Rope": ("M_BoatSurface", (0.62, 0.64, 0.68), 0.75, 0.0, 0.0, 0.0, 0.50),         # braided polyester sheets
    # Graphics G6: the marina's variety (build_berthed.py variants): cover canvases, a poly tarp, a flaked Dacron main,
    # fender covers, a cooler lid.
    "SailCoverRed": ("M_BoatSurface", (0.13, 0.016, 0.022), 0.8, 0.0, 0.0, 0.0, 0.6),   # burgundy acrylic canvas
    "SailCoverGreen": ("M_BoatSurface", (0.014, 0.06, 0.03), 0.8, 0.0, 0.0, 0.0, 0.6),  # forest green
    "SailCoverTan": ("M_BoatSurface", (0.30, 0.25, 0.17), 0.85, 0.0, 0.0, 0.0, 0.6),    # sun-faded tan
    "Tarp": ("M_BoatSurface", (0.07, 0.085, 0.10), 0.8, 0.0, 0.0, 0.0, 0.5),           # grey canvas cockpit cover
    "Dacron": ("M_BoatSurface", (0.68, 0.66, 0.60), 0.55, 0.0, 0.0, 0.0, 0.3),          # off-white sailcloth
    "FenderBlue": ("M_BoatSurface", (0.02, 0.04, 0.12), 0.95, 0.0, 0.0, 0.0, 0.6),      # navy fleece fender covers
    "CoolerLid": ("M_BoatSurface", (0.04, 0.14, 0.42), 0.45, 0.0, 0.0, 0.0, 0.05),
    "MastAluminium": ("M_BoatMast", (0.78, 0.79, 0.81), 0.32, 1.0, 0.0, 0.0, 0.0),
    "CarbonMast": ("M_BoatMast", (0.025, 0.025, 0.028), 0.3, 0.0, 0.6, 0.0, 0.0),        # the maxi's mast: clear-coated carbon that bends
    # Boat fidelity 1: the rest of the shared library for the hero models to come.
    "PaintedAluminium": ("M_BoatSurface", (0.80, 0.80, 0.78), 0.35, 0.0, 0.6, 0.0, 0.05),  # white two-pack on spars, stanchions
    "Rubber": ("M_BoatSurface", (0.025, 0.025, 0.026), 0.70, 0.0, 0.0, 0.0, 0.10),         # EPDM gaskets, PVC rub strake, hiking-strap backing
    # Texture loop, webbing and rubber (docs/texloop-rubber): woven black polyester webbing (the dinghies' hiking straps), kind 14
    "Webbing": ("M_BoatSurface", (0.022, 0.022, 0.024), 0.85, 0.0, 0.0, 0.0, 0.50),
    "Sailcloth": ("M_BoatSurface", (0.80, 0.79, 0.74), 0.50, 0.0, 0.0, 0.0, 0.30),        # resinated Dacron on furled and flaked sails
    # Part detail loop (JibHank): UV-stabilised white nylon mouldings (hanks, plastic fittings) and the brass of their pistons
    "WhitePlastic": ("M_BoatSurface", (0.74, 0.72, 0.66), 0.32, 0.0, 0.0, 0.0, 0.10),
    "Brass": ("M_BoatSurface", (0.78, 0.58, 0.28), 0.30, 1.0, 0.0, 0.0, 0.0),
    # Part detail loop (MastheadFly): red reflective film on wind indicators and reflector tabs
    "RedPlastic": ("M_BoatSurface", (0.62, 0.035, 0.03), 0.28, 0.0, 0.0, 0.0, 0.05),
    # Part detail loop (marks, docs/part-detail-loop/marks.md): the course marks' sun-faded orange PVC (a soft vinyl sheen,
    # not a gloss), the scummed band at their waterline (algae and lake silt over the orange), and the crew-overboard
    # horseshoe's faded yellow vinyl.
    "MarkVinyl": ("M_BoatSurface", (0.83, 0.11, 0.013), 0.40, 0.0, 0.30, 0.0, 0.05),
    "MarkScum": ("M_BoatSurface", (0.11, 0.075, 0.025), 0.62, 0.0, 0.0, 0.0, 0.30),
    "MOBVinyl": ("M_BoatSurface", (0.83, 0.55, 0.012), 0.42, 0.0, 0.25, 0.0, 0.05),
    # J-Class 15 (docs/jclass-15): Bluebonnet's own, at her slice 11 build's new colours (Tools/shipkit/jclass): sand-cast bronze
    # (finish_bluebonnet.json Bronze, sRGB 150 104 60), three-strand manila (standing_bluebonnet.json Rope, sRGB 196 168 118 held
    # to the Rope001 scan as weathering.py does) and varnished teak brightwork (deck_bluebonnet.json Wood, sRGB 124 70 32).
    "CastBronze": ("M_BoatSurface", (0.305, 0.138, 0.045), 0.38, 1.0, 0.0, 0.0, 0.0),
    "Manila": ("M_BoatSurface", (0.519, 0.392, 0.235), 0.80, 0.0, 0.0, 0.0, 0.50),
    "VarnishedTeak": ("M_BoatSurface", (0.202, 0.061, 0.0144), 0.20, 0.0, 1.0, 0.0, 0.15),
    # J-Class 15: her laid deck (kind 18): bare teak at her build's colour (deck_bluebonnet.json Teak, sRGB 176 140 102),
    # its planks, black seams, butts, king plank and nibbed covering boards drawn from the deck's own UVs (BOAT_LAID).
    "LaidTeak": ("M_BoatSurface", (0.434, 0.262, 0.133), 0.62, 0.0, 0.0, 0.0, 0.5),
    # Catalina 22 slice 8 (docs/c22-9): her new finishes (L0, Tools/shipkit/catalina22/textures/textures_c22.json "finish"),
    # aged by BOAT_CODE's Age and Care. The moulded liner (an inside gelcoat, softer gloss), the vinyl headliner, the
    # varnished teak-and-holly sole and the joinery's teak laminate, the cushions' olive and the curtain's tan
    # upholstery fabric, the white vinyl rubrail and her blue ablative bottom paint (the J/22's Antifouling is near-black).
    "Liner": ("M_BoatSurface", (0.78, 0.77, 0.72), 0.35, 0.0, 0.3, 0.0, 0.10),
    "Headliner": ("M_BoatSurface", (0.74, 0.73, 0.68), 0.55, 0.0, 0.0, 0.0, 0.20),
    "Sole": ("M_BoatSurface", (0.30, 0.15, 0.06), 0.25, 0.0, 0.7, 0.0, 0.15),
    "Laminate": ("M_BoatSurface", (0.36, 0.20, 0.09), 0.50, 0.0, 0.0, 0.0, 0.15),
    "Cushion": ("M_BoatSurface", (0.11, 0.12, 0.065), 0.90, 0.0, 0.0, 0.0, 0.60),
    "Curtain": ("M_BoatSurface", (0.42, 0.34, 0.20), 0.90, 0.0, 0.0, 0.0, 0.60),
    "RubrailWhite": ("M_BoatSurface", (0.70, 0.70, 0.68), 0.50, 0.0, 0.0, 0.0, 0.10),
    "AntifoulingBlue": ("M_BoatSurface", (0.022, 0.045, 0.13), 0.80, 0.0, 0.0, 0.0, 0.60),
}

# Boat fidelity 1: each slot's kind in the shared library (BOAT_CODE's Surface): 1 gelcoat, 2 non-skid, 3 stainless,
# 4 anodised aluminium, 5 painted aluminium, 6 varnished wood, 7 bare wood, 8 rubber, 9 rope, 10 sailcloth, 11 canvas,
# 12 galvanised or plain steel, 13 black moulded plastic (texture loop: weathering only, no detail map), 14 woven webbing
# (texture loop, webbing and rubber: the canvas weave at 2 cm), 15 smoked acrylic glazing (texture loop: weathering only,
# no detail map), 16 sand-cast bronze and 17 three-strand manila (J-Class 15: their own maps, BOAT_OWN_MAPS), 18 a laid teak deck
# (J-Class 15: bare teak drawn as planks from the deck's UVs, BOAT_LAID); unlisted slots
# (crew, other plastics, crew glasses, antifouling) are 0: no detail map, no extra weathering.
BOAT_SURFACE = {
    "Topsides": 1, "Deck": 1, "NonSkid": 2, "Bootstripe": 1, "CoveStripe": 1, "Graphics": 1, "Carbon": 1, "CarbonMast": 1,
    "Stainless": 3, "Aluminium": 4, "MastAluminium": 4, "PaintedAluminium": 5, "Wood": 6, "WoodMahogany": 6, "Teak": 7, "Rubrail": 8, "Rubber": 8, "BlackPlastic": 13,
    "CabinWindow": 15,
    "Rope": 9, "Dacron": 10, "Sailcloth": 10, "Webbing": 14,
    "SailCover": 11, "SailCoverRed": 11, "SailCoverGreen": 11, "SailCoverTan": 11, "Tarp": 11,
    "CastBronze": 16, "Manila": 17, "VarnishedTeak": 6, "LaidTeak": 18,
    "Liner": 1, "Sole": 6, "Laminate": 6, "Cushion": 11, "Curtain": 11, "RubrailWhite": 8,   # Catalina 22 (docs/c22-9)
}


# pc/boat-slots: each material slot is a draw and a Nanite shading bin, so slots of the one parent are folded into packs
# (Tools/blender/boat_packs.json, shared with the Blender builders; mirrored by BoatPacks.h). A packed face carries its
# entry in UV1.x, and MI_Boat_<Pack> holds every entry's library values: P<k>C colour, P<k>A (roughness, metallic,
# clear coat, non-skid), P<k>B (porosity, surface, hull, grain). The entry is uniform over a triangle, so BOAT_CODE's
# branches on Surface stay coherent.
import json
BOAT_PACKS = {k: v for k, v in json.load(open(os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "Tools", "blender", "boat_packs.json"))).items()
              if not k.startswith("_")}
PACK_SIZE = 8
PACK_OUTS = ("R", "Metal", "Coat", "NonSkid", "Porosity", "Surface", "IsHull", "Grain")
PACK_SELECT_CODE = ("int k = (int)(PackUV.x + 0.5);\nfloat4 c = P0C, a = P0A, b = P0B;\n"
                    + "".join(f"if (k == {k}) {{ c = P{k}C; a = P{k}A; b = P{k}B; }}\n" for k in range(1, PACK_SIZE))
                    + "oR = a.x; oMetal = a.y; oCoat = a.z; oNonSkid = a.w; oPorosity = b.x; oSurface = b.y; oIsHull = b.z; oGrain = b.w;\n"
                    + "return float4(c.rgb, 1.0);")


def boat_slot_values(slot):
    """A library slot's material values: colour, then the scalars by parameter name."""
    parent, col, rough, metal, coat, nonskid, porosity = BOAT_LIBRARY[slot]
    return col, {"Roughness": rough, "Metallic": metal, "ClearCoat": coat, "NonSkid": nonskid, "Porosity": porosity,
                 "IsHull": 1.0 if slot == "Topsides" else 0.0, "Grain": 1.0 if slot in ("Wood", "WoodMahogany", "Teak", "VarnishedTeak", "LaidTeak", "Sole", "Laminate") else 0.0,
                 "Surface": float(BOAT_SURFACE.get(slot, 0))}


def boat_instance(name, parent):
    path = f"{BOAT_FOLDER}/{name}"
    # Updated in place (never deleted): the boat meshes reference these instances.
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        mi = unreal.load_asset(path)
    else:
        mi = ASSETS.create_asset(name, BOAT_FOLDER, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, parent)
    return mi


def build_boat_library():
    # A finish change only replaces the shared graphs. Preserve the existing slot tables.
    if os.environ.get("FINISHES_ONLY") == "1":
        build_boat_surface("M_BoatSurface", False)
        build_boat_surface("M_BoatMast", True)
        build_boat_surface("M_BoatPacked", False, packed=True)
        return
    parents = {"M_BoatSurface": build_boat_surface("M_BoatSurface", False), "M_BoatMast": build_boat_surface("M_BoatMast", True)}
    for slot, (parent, *_rest) in BOAT_LIBRARY.items():
        mi = boat_instance(f"MI_Boat_{slot}", parents[parent])
        col, values = boat_slot_values(slot)
        MEL.set_material_instance_vector_parameter_value(mi, "Color", unreal.LinearColor(col[0], col[1], col[2], 1.0))
        for pname, value in values.items():
            MEL.set_material_instance_scalar_parameter_value(mi, pname, value)
        # J-Class 15: the slot's own detail maps (kinds 16 and 17)
        for (_pin, pname), asset in zip(BOAT_OWN_PINS, BOAT_OWN_MAPS.get(slot, ())):
            path = f"/Game/Boats/Detail/{asset}"
            if unreal.EditorAssetLibrary.does_asset_exist(path):
                MEL.set_material_instance_texture_parameter_value(mi, pname, unreal.load_asset(path))
            else:
                unreal.log_warning(f"MI_Boat_{slot}: no {path} yet (run import_boat_detail.py, then build_boat_library)")
        # J-Class 15: a laid deck's switch and numbers (kind 18)
        # (Set on those slots only: every other instance keeps the parent's permutation.)
        if slot in BOAT_LAID:
            MEL.set_material_instance_static_switch_parameter_value(mi, "LaidDeck", True)
            for pname, value in laid_values(slot).items():
                MEL.set_material_instance_vector_parameter_value(mi, pname, unreal.LinearColor(*value))
        MEL.update_material_instance(mi)
        unreal.EditorAssetLibrary.save_loaded_asset(mi)
    packed = build_boat_surface("M_BoatPacked", False, packed=True)
    for pack, entries in BOAT_PACKS.items():
        if len(entries) > PACK_SIZE or any(BOAT_LIBRARY[e][0] != "M_BoatSurface" for e in entries):
            raise RuntimeError(f"{pack}: at most {PACK_SIZE} entries, all on M_BoatSurface")
        mi = boat_instance(f"MI_Boat_{pack}", packed)
        for k, slot in enumerate(entries):
            col, v = boat_slot_values(slot)
            for s, value in (("C", (col[0], col[1], col[2], 1.0)), ("A", (v["Roughness"], v["Metallic"], v["ClearCoat"], v["NonSkid"])),
                             ("B", (v["Porosity"], v["Surface"], v["IsHull"], v["Grain"]))):
                MEL.set_material_instance_vector_parameter_value(mi, f"P{k}{s}", unreal.LinearColor(*value))
        MEL.update_material_instance(mi)
        unreal.EditorAssetLibrary.save_loaded_asset(mi)


# ---------------------------------------------------------------- sails (Visual V3)
# Sails look: the jib window's shape (UV0 metres from the tack, UV2.x from the leech), shared by SAIL_CODE's shading and
# M_SailCloth's opacity mask (JIB_WINDOW_MASK), so the depth pass doesn't run the whole sail shader for it.
JIB_WINDOW = r"""float win = 0.0, winEdge = 0.0, winSdf = 1.0;
if (Window > 0.5)
{
    // (Jib window: Bean's broadside of a J/22 under sail, scaled by its 8.3 m luff: a strip about 0.36 of the chord wide and
    // 0.37 m tall, centred 0.42 of the chord aft of the luff and 1.0 m above the foot. It had been 0.44 of the chord by
    // 0.84 m, lower and further forward: nearly three times the area, a large pane from the helm.)
    // docs/sail-window/: in metres, with 40 mm round corners (a sailmaker cuts the film round: square corners split). winSdf
    // is the distance outside the cut (negative inside); the film runs on 20 mm under the cloth (winEdge), sewn there.
    float2 wc = float2(0.42f * (UV0.x + UV2.x), 1.0f), wh = float2(max(0.18f * (UV0.x + UV2.x), 0.15f), 0.19f);
    float2 wd = abs(float2(UV0.x, UV0.y) - wc) - (wh - 0.04f);
    winSdf = length(max(wd, 0.0f)) + min(max(wd.x, wd.y), 0.0f) - 0.04f;
    win = 1.0 - smoothstep(-0.004, 0.0, winSdf);
    winEdge = (1.0 - smoothstep(0.018, 0.022, winSdf)) * (1.0 - win);
}"""

# docs/sail-window/: clear PVC lets the view through and reflects the sky by Fresnel (n about 1.54: 4.5% square on, a
# mirror at grazing), with a few percent of milky haze. The mask draws a window pixel with that chance (dithered; the
# temporal AA blends it), and SAIL_CODE shades the drawn ones as the film's mirror and haze (Detail: High and Ultra).
# Medium keeps the flat 12% veil.
JIB_WINDOW_MASK = JIB_WINDOW + """
float cosV = abs(dot(normalize(VN), normalize(CamV)));
float fres = 0.045 + 0.955 * pow(1.0 - cosV, 5.0);
// Foiler: seven opaque batten sleeves, luff, corner patches and edge bindings.
if (Cloth > 1.5)
{
    float k = sqrt(1.0 + LeechLean * LeechLean);
    float period = k * Height / 8.0;
    float lane = (UV0.y * k + LeechLean * UV2.x / k) / period;
    float bd = abs(lane - clamp(round(lane),1.0,7.0)) * period;
    float corner = min(length(float2(min(UV0.x, UV2.x), UV0.y)), Height - UV0.y);
    float edge = min(min(UV0.x - .075, UV2.x - .036), min(UV0.y - .030, corner - .18));
    float clearK = smoothstep(-.003,.003,min(edge, bd - .027));
    float milk = .25 + .35 * saturate(Age / 8.0);
    return lerp(1.0, saturate(milk + fres), clearK);
}
float cover = Detail > 0.5 ? saturate(fres + 0.04) : 0.12;
return 1.0 - (1.0 - cover) * win;"""


# Texture loop, sailcloth (docs/texloop-sailcloth/): the cloth's Time and Dirt from Age and Care, the same split as
# Tools/texloop/sailcloth_swatch.py's wear_split (the CPU swatches the loop scores), which mirrors the shared loop's
# Tools/texloop/wear.py (time_k, dirt_k): Time rises fast in the first year, then slowly over decades; Dirt is mostly
# (1 - Care), quick in the first year.
SAIL_WEAR_SPLIT = """sTime = saturate(0.25 * (1.0 - exp(-Age / 0.75)) + 0.75 * (1.0 - exp(-Age / 18.0)));
    sDirt = saturate((1.0 - exp(-Age)) * (0.15 + 0.85 * (1.0 - saturate(Care))));"""

LIVE_SAIL_FINISH = r"""
// UV0 measures the unstrained cloth in metres. Scale the reinforcement
// patterns with the sail but keep stitching and yarn at their real sizes.
if (liveSuit && Detail > 0.5 && !furling)   // (the furling membrane draws its own: SAIL_CODE)
{
    bool dyedPanels = Layout > 0.5 && Layout < 2.5;
    bool membrane = Layout > 3.5 && Layout < 4.5;
    bool lsNylon = Layout > 4.5;
    float sizeK = clamp(Height / 7.6, 0.75, 3.8);
    float cutScale = clamp(sizeK,1.0,2.3);
    float jPx = max(0.0003, Depth * 0.0000125);
    float clothOnly = (1.0 - win) * (1.0 - mark);
    float jNear = 1.0 - smoothstep(460.0, 1350.0, Depth);
    float jBack = saturate(-dot(Nf, normalize(SunDir)));
    float jSun = saturate(dot(Nf, normalize(SunDir)));
    float jSky = 1.0 - jSun;
    // Fill on the shadow face follows the sky. The transmitted part
    // stays warm, with a stronger contrast where layers overlap.
    float3 jTint = float3(1,1,1);
#if !RAYHITGROUPSHADER && !defined(LUMEN_CARD_CAPTURE)
    float3 js = MaterialExpressionSkyLightEnvMapSample(float3(0,0,1), 1.0);
    float jy = dot(js, float3(0.2126,0.7152,0.0722));
    jTint = lerp(jTint, clamp((js + 0.005) / (jy + 0.005),0.68,1.58), 0.58 * jSky * jy / (jy + 0.03));
#endif
    // Trim tapes at three heights. Stop short of the bolt rope and the
    // leech hem. The main's tapes pass between the two sets of numbers.
    float3 heights = isJib ? float3(0.23,0.49,0.73) : float3(0.245,0.447,0.764);
    float3 gaps = abs(UV1.y - heights) * Height;
    float lineDist = min(gaps.x,min(gaps.y,gaps.z));
    float endGap = min(UV0.x - 0.095, UV2.x - 0.115);
    float halfTape = 0.019 * cutScale;
    float tape = (1.0 - smoothstep(halfTape-jPx,halfTape+jPx,lineDist)) * smoothstep(-jPx,jPx,endGap);
    tape *= saturate(2.0*halfTape/jPx) * clothOnly;
    if (dyedPanels || cotton || lsNylon) tape = 0.0;
    float tick = (1.0 - smoothstep(0.005-jPx,0.005+jPx,abs(UV1.x - 0.48) * (UV0.x+UV2.x))) * tape;

    // Overlapped seams with a double row of thread. Bridge the jump
    // between the fine stitch normals and the silhouette of a distant seam.
    // Keep the lap on the actual seam, including the radial sections of
    // multihull sails and the head of a spinnaker.
    float lsLap = (frac(panelCoord / pw + 0.5) - 0.5) * pw;
    float edge = seamDist - (cotton ? 0.0159f : 0.013f);
    float folded = 1.0 - smoothstep(-jPx, jPx, edge);
    float strand = (1.0 - smoothstep(0.0006,0.0015+jPx,abs(edge + 0.003))) * saturate(0.0025/jPx);
    float lapRise = exp(-abs(edge) / 0.005) * sign(lsLap) * jNear;
    float2 acrossSeam = float2(-LeechLean,1.0) / leechK;
    if (cotton) acrossSeam = float2(-1.0,-LeechLean) / leechK;
    if (Layout > 3.5) acrossSeam = float2(0.0,1.0);
    if (Layout > 2.5 && Layout < 3.5 && UV1.y < 0.55) acrossSeam = normalize(float2(UV1.y,1.001-UV1.x));
    float2 jSlope = acrossSeam * (0.12 * lapRise + 0.055 * sin(UV0.x * 61.0 + panel * 4.0) * exp(-seamDist * 25.0) * jNear);
    float hem = min(min(UV0.x - 0.038*cutScale,UV2.x - 0.046*cutScale),UV0.y - 0.047*cutScale);
    float binding = 1.0 - smoothstep(-jPx,jPx,hem);
    float rim = (1.0 - smoothstep(0.001,0.004+jPx,abs(hem))) * saturate(0.006/jPx);

    // Five tapered reinforcing panels radiate from the clew. A rolled
    // foot takes a few longer diagonal folds out of the lower corners.
    float jRadius = sqrt(cr2);
    float gores = cth * (5.0 / 1.5707963);
    float fanDist = abs(frac(gores + 0.5) - 0.5) * jRadius * 0.31416;
    float reach = ((isJib ? 0.48f : 0.64f) + 0.09 * sin(floor(gores) * 2.1)) * sizeK;
    float fan = 1.0 - smoothstep(reach-jPx,reach+jPx,jRadius);
    float fanSeam = max(fan * (1.0 - smoothstep(0.004,0.009+jPx,fanDist)),
                     1.0 - smoothstep(0.002,0.007+jPx,abs(jRadius-reach)));
    float2 fromTack = max(UV0.xy,float2(0.001,0.001));
    float tRad = length(fromTack);
    float tAngle = atan2(fromTack.y,fromTack.x);
    float2 pull = float2(-fromTack.y,fromTack.x) / tRad;
    float tension = exp(-tRad * 1.55) * smoothstep(0.06,0.28,tRad) * jNear;
    float rake = sin(23.0*tAngle + 2.8*tRad + 1.7*sin(7.0*tAngle));
    jSlope += 0.19 * tension * pull * rake;
    jSlope += 0.16 * jNear * exp(-jRadius * 1.45) * float2(cb,ca) / jRadius * sin(25.0*cth + 4.1*jRadius);
    // Broad, uneven gathers beside the bolt rope, fading into the belly.
    float gather = exp(-UV0.x * 3.5) * (0.4 + 0.6 * sin(5.4*UV0.y + 0.8)) * jNear;
    float folds = 31.0*UV0.y + 6.0*UV0.x + 1.35*sin(8.3*UV0.y - 5.0*UV0.x);
    jSlope.y += 0.13 * gather * sin(folds);
    // A short strip of webbing spreads each hank load onto the luff.
    float stations = rigData.y + 1.0;
    float tabY = abs(frac(UV1.y * stations + 0.5) - 0.5) * Height / stations;
    float tabDist = max(tabY - 0.024, UV0.x + 0.45 * tabY - 0.098);
    float tabK = rigData.y > 0.5 ? (1.0 - smoothstep(-jPx,jPx,tabDist)) * step(0.5/stations,min(UV1.y,1.0-UV1.y)) : 0.0f;
    float tabRim = tabK * (1.0 - smoothstep(0.001,0.004+jPx,abs(tabDist+0.006)));
    // Cotton already reads the dedicated duck weave. Film, unlike Dacron,
    // has a fine reinforcement grid and no raised polyester weave.
    float texK = 1.0 - smoothstep(100.0,400.0,Depth);
    if (!cotton && !film && !membrane && texK > 0.0)
    {
        float2 threads = Texture2DSample(ClothN, View.MaterialTextureBilinearWrapedSampler, UV0/0.04).rg * 2.0 - 1.0;
        jSlope -= (lsNylon ? 0.38f : 0.8f) * texK * threads;
    }
    NormalTS = normalize(NormalTS - clothOnly * float3(jSlope,0.0));

    float shade = 1.0 - 0.065 * min(layers,3.0) - 0.11 * binding - 0.15 * rim
        - 0.085 * folded - 0.22 * strand - 0.075 * fan - 0.22 * fanSeam;
    shade *= 1.0 - 0.16 * abs(gather) * pow(saturate(cos(folds)),4.0) - 0.14 * tension * rake * rake;
    // Flaking creases and seam gathers also interrupt transmitted light.
    // This keeps thin folds legible when seen from the shadow side.
    float puckerShade = saturate(abs(lapRise) * 0.13 + 0.11 * crinkle + 0.10 * fold
                      + 0.18 * tabK + 0.27 * tabRim + 0.12 * jNear * abs(gather * sin(folds)));
    shade *= 1.0 - puckerShade;
    float panelGain = (panel - 0.5) * 0.105;
    float3 whiteBalance = float3(1.015,1.055,1.115);
    if (dyedPanels || lsNylon) whiteBalance = float3(0.98,0.98,1.00);
    if (cotton) whiteBalance = float3(0.89,0.91,0.96);
    col *= lerp(float3(1,1,1), jTint * whiteBalance * (1.08 + 0.19 * jSky + panelGain) * max(0.42,shade), clothOnly);
    Transmit *= lerp(float3(1,1,1), float3(1.22,1.26,1.33) * (1.0 + 0.34 * jBack + panelGain)
                     * (1.0 - 0.5 * fan) * (1.0 - 0.55 * fanSeam) * (1.0 - 0.42 * binding), clothOnly);
    Transmit *= 1.0 - clothOnly * (0.65 * puckerShade + 0.36 * tabK);
    // A heavy pocket casts a soft shadow beyond the stitched edge. Keep
    // the whole batten visible on a square top, even from the helm.
    float pocketShade = FullBattens * (1.0 - smoothstep(0.026,0.062+jPx,battenDist)) * saturate(0.065/jPx);
    col *= 1.0 - 0.22 * pocketShade * clothOnly;
    Transmit *= 1.0 - 0.50 * pocketShade;
    if (film || membrane)
    {
        // Diagonal scrim on the clear laminate and a wider spread of
        // fibres on the black racing membrane. Fade before aliasing.
        float2 uvBias = float2(UV0.x+UV0.y,UV0.x-UV0.y);
        float pitch = film ? 0.064f : 0.16f;
        float2 gapsBias = abs(frac(uvBias / pitch + 0.5) - 0.5) * pitch;
        float scrimK = (1.0-smoothstep(0.0008,0.002+jPx,min(gapsBias.x,gapsBias.y)))
                     * saturate(0.004/jPx) * (1.0-smoothstep(0.12,0.4,jPx/pitch));
        float sleeve = 1.0 - smoothstep(0.095-jPx,0.095+jPx,UV0.x);
        float edging = saturate(max(sleeve,binding) + pocketShade + 0.55 * fan + 0.32 * folded);
        if (film)
        {
            float3 filmCol = col * float3(0.69,0.78,0.86) * (1.0 - 0.55*scrimK);
            col = lerp(col, lerp(filmCol,float3(0.022,0.039,0.054),0.90*edging),clothOnly);
            Transmit *= 1.0 - 0.92*edging;
        }
        else
        {
            col += (0.028 + 0.065*scrimK + 0.09*fibre) * float3(0.78,0.87,1.0) * clothOnly;
            col *= 1.0 - 0.65 * edging * clothOnly;
        }
        Rough = lerp(Rough,0.245 + 0.18*edging + 0.10*scrimK,clothOnly);
    }
    float3 tapeInk = membrane ? float3(0.72,0.77,0.78) : float3(0.018,0.070,0.155);
    col = lerp(col, tapeInk * (0.85 + 0.4*jSun), tape);
    col = lerp(col, float3(0.55,0.62,0.67), tick);
    Transmit *= 1.0 - 0.90 * tape;
    Rough = lerp(Rough,0.37,tape);
    Rough = saturate(Rough + clothOnly * (0.055 * folded + 0.05 * binding - 0.07 * (1.0-sTime)));
}
"""


SAIL_CODE = r"""
// Visual V3 sail cloth. UV0: metres (x along the chord from the luff, y up from the foot); UV1: normalized planform;
// UV2.x: metres from the leech. Crosscut seams every 0.9 m, batten pockets on the main's leech, the class insignia and
// sail number from the marks atlas (top half insignia, bottom half number).
// Visual V7: per-class layouts (Layout 0 crosscut, 1 the Sunfish's striped sail, 2 the Hobie's coloured panels, 3 tri-radial
// panels for the bigger multihulls), BattenCount pockets (FullBattens: luff to leech).
// The prologue's maxi: Layout 4, a moulded membrane (carbon and aramid fibre paths laid along the load lines from the
// corners, between black film; a few wide laminated panels with horizontal seams; glossy, nearly opaque).
// Sails look (docs/sails-look): a crosscut sail's panels meet the leech at right angles, so the seams slope down toward
// the luff (LeechLean: the leech's forward travel per metre of height, from the sail's strips). alongLeech is the
// distance along the leech in metres; PanelWidth is the class's cloth width (0.9 m Dacron on the keelboats, narrower on
// the dinghies). The batten pockets and the coloured panels follow the same lines.
float leechK = sqrt(1.0f + LeechLean * LeechLean);
float alongLeech = UV0.y * leechK + LeechLean * UV2.x / leechK;
float4 rigData = GetPrimitiveData(Parameters).CustomPrimitiveData[0];
bool liveSuit = rigData.x > 0.5;
bool isJib = rigData.x == 2.0;
bool film = rigData.z > 0.5;
// Cloth 1: cotton (the J), 2: film over scrim (the moth), each with its own maps; the Gallery's samples too, not only the
// live suit.
bool scrimFilm = Cloth > 1.5;
bool cotton = Cloth > 0.5 && !scrimFilm;
// The J-Class builder specifies vertical 18-inch cotton panels with a
// 1.25 inch lap. The cloth width is measured perpendicular to the leech.
float panelCoord = cotton ? UV2.x / leechK : alongLeech;
float pw = max(PanelWidth, 0.2f);
if (cotton) pw = 0.42545;
// Cut 1 is the small trailer-sailer, 2 the J and 3 the square-top cruising cat (the J's working canvas runs parallel to
// the leech; other crosscuts meet it square); 4 and 5 the frigate's canvas.
bool weekender = Cut > 0.5 && Cut < 1.5;
bool nylon = Layout > 4.5 && Layout < 5.5;
bool furling = Layout > 5.5;  // 6: taffeta-faced membrane, battens roll into the spar parallel to the luff.
float px = max(Depth, 1.0) * 0.000008;
#if !RAYHITGROUPSHADER && !defined(LUMEN_CARD_CAPTURE)
    px = max(px, 0.6 * max(length(ddx(UV0)), length(ddy(UV0))));
#endif
// The frigate has its own shaped canvas and sewn-on reef bands in the mesh.
// UV0.x counts from a whole panel to port of centre. Staysails use UV2.x,
// already measured perpendicular to their leech (shipkit/frigate/sails.py).
if (Cut > 3.5)
{
    float x = Cut < 4.5 ? UV0.x : UV2.x;
    float y = 1.0 - UV0.y;
    float dist = abs(frac(x / pw + .5) - .5) * pw;
    float halfLap = .01905; // 1.5 inch overlap
    float overlap = (1.0 - smoothstep(halfLap-px, halfLap+px, dist)) * saturate(.055/px);
    float hems = 1.0 - smoothstep(.032-px,.032+px, min(y, UV2.x));
    float ridge = (1.0 - smoothstep(.001,.005,abs(dist-halfLap))) * saturate(.004/px);
    float needle = (1.0 - smoothstep(.0004,.0013,abs(dist-.012))) * (1.0 - smoothstep(.0006,.002,px));
    float3 flax = float3(.702,.50,.219);
    float2 thread = float2(0,0);
    #if !RAYHITGROUPSHADER
        float2 st = float2(x,y) / .071;
        flax = Texture2DSample(SailWeave, SailWeaveSampler, st).rgb;
        thread = Texture2DSample(SailNormal, SailNormalSampler, st).xy * 2.0 - 1.0;
    #endif
    float tone = .975 + .045 * frac(sin(floor(x/pw)*12.9898)*43758.5453);
    float3 linen = C.rgb * tone * (.76 + .34*flax.r);
    float fold = saturate(overlap + hems);
    float dirt = saturate(Age * .025) * (1.0 - .6 * Care);
    linen *= 1.0 - dirt * (.7 + .3 * flax.b) - .12*fold - .17*ridge - .32*needle;
    NormalTS = normalize(float3(thread * .82 + float2(ridge * .18 * sign(frac(x/pw)-.5),0),1));
    Rough = .78 + .07 * (flax.g-.5);
    Metal = 0.0;
    Transmit = linen * .29 * (1.0 - .54*fold);
    return linen;
}
// (Cotton keeps its cloth-width panels, panelCoord; the furling membrane its curved joins.)
float joinY = furling ? UV0.y - 0.12 * UV1.x * (1.0 - UV1.x) : panelCoord;
float seamDist = abs(frac(joinY / pw + 0.5) - 0.5) * pw;
float seamAlong = furling ? UV0.x : (cotton ? alongLeech : UV2.x / leechK);
float leechLen = Height * leechK;
if (nylon)
{
    seamAlong = UV1.y > 0.74 ? UV0.y : UV0.x;
    // Realism audit 7: a spinnaker's panels (Layout 5): horizontal cloths across the body every PanelWidth, and in the
    // top quarter the radial head, its seams fanning down from the head (in the normalized planform, a fan from the head
    // is a line of constant UV1.x: the chord in metres is UV0.x + UV2.x), each crossing seam taped.
    float body = abs(frac(UV0.y / pw + 0.5) - 0.5) * pw;
    float chord = UV0.x + UV2.x;
    float radial = abs(frac(UV1.x * 7.0 + 0.5) - 0.5) / 7.0 * chord;
    seamDist = lerp(body, min(radial, abs(UV1.y - 0.74) * Height), smoothstep(0.73, 0.75, UV1.y));
}
else if (!furling && Layout > 3.5)
{
    seamDist = abs(frac(UV0.y / 3.4 + 0.5) - 0.5) * 3.4;
}
else if (!furling && Layout > 2.5)
{
    // Tri-radial: seams fan out from the clew (UV1 (1, 0)) and the head, crossing at the sail's middle.
    float2 fromClew = float2(1.0 - UV1.x, UV1.y);
    float ang = atan2(fromClew.y, fromClew.x + 1e-3);
    float fan = abs(frac(ang / 0.16 + 0.5) - 0.5) * 0.16 * length(fromClew) * Height;
    seamDist = lerp(fan, seamDist, step(0.55, UV1.y));
}
// Use metres, including on a shortened chord. UV2.y is the unreefed foot width.
// A pocket ends at the leech and either the foot/luff or a closed stop on the cloth.
// Half the finished lap. The J has 1.25 inch overlaps on 18 inch cloths.
float lap = furling ? 0.019f : (cotton ? 0.015875 : 0.010);
float seam = 1.0 - smoothstep(lap - px, lap + px, seamDist);
float ribWidth = furling ? 0.044f : (cotton ? 0.035 : (weekender ? 0.0225 : (Cut > 2.5 ? 0.030 : 0.027)));
float across = 100.0, stop = 100.0;
float battenDist = 100.0;
float catHeights[6] = { 0.206, 0.368, 0.529, 0.703, 0.865, 0.968 };
for (int i = 1; i <= 8; i++)
{
    if (i > (int)BattenCount) break;
    float vb = weekender ? 0.25 * i + 0.02 : i / (BattenCount + 1.0);
    if (Cut > 2.5) vb = catHeights[min(i-1,5)];
    float offset = furling ? UV0.x - UV2.y * ((i - 0.45) / BattenCount)
                           : alongLeech - leechLen * vb;
    bool middle = i == 2 || i == 3;
    float reach = furling ? 0.65 + 0.13 * i : (cotton ? (middle ? 2.1 : 1.5) : (middle ? 0.70 : 0.45));
    if (weekender && !furling) reach = i == 2 ? 0.55 : 0.42;
    // A jib's short pockets (the J/22 suit): a fifth of the chord, at most 38 cm.
    if (isJib && FullBattens < 0.5 && !furling) reach = min(0.38, 0.20 * (UV0.x + UV2.x));
    // (battenDist: the live suit's pocket shading, LIVE_SAIL_FINISH)
    if (Battens > 0.5 && UV2.x < (FullBattens > 0.5 ? 50.0 : reach)) battenDist = min(battenDist, abs(offset));
    if (abs(offset) < abs(across))
    {
        across = offset;
        stop = FullBattens > 0.5 ? (furling ? UV0.y : UV0.x) : reach - UV2.x;
    }
}
float pocketD = max(abs(across) - ribWidth, -stop);
float batten = Battens * (1.0 - smoothstep(-px, px, pocketD));
float mark = 0.0;
float through = 0.0;
float3 ink = float3(0.0, 0.0, 0.0);
if (Marks > 0.5)
{
    // Graphics G3: the number is SailDigits digits of SailNum, each from the atlas's digit strip (bottom half: ten cells).
    // Both sides carry the insignia and the number, each reading right from its own side (before, the starboard side
    // read mirrored): the starboard set is looked up mirrored along the chord, the port set's number a row below it (the
    // class rule, so the two don't show through each other; the insignia are back to back). Face is +1 on the starboard
    // face. Set 0 is this face's (its ink), set 1 the other side's (only its shadow against the light).
    float nd = max(SailDigits, 1.0);
    float bw = min(0.58, 0.145 * nd);
    for (int s = 0; s < 2; s++)
    {
        bool stbd = (s == 0) == (Face > 0.0);
        float a = 0.0;
        float3 c = float3(0.0, 0.0, 0.0);
        float2 r0 = (UV1 - float2(0.30, 0.79)) / float2(0.46, 0.09);
        float2 r1 = (UV1 - float2(0.53 - 0.5 * bw, stbd ? 0.62 : 0.48)) / float2(bw, 0.12);
        // docs/sail-aliasing/: the atlas is read at the mip its footprint needs (it was read at mip 0, and the number's thin "1"
        // broke into a dashed stroke at a chase camera's distance). The gradients are taken here, before the branches, from
        // the continuous coordinates (the digit's cell is picked by a floor, which has no useful derivative). A ray-tracing
        // hit shader has no screen derivatives: it keeps mip 0.
        float2 uvIns = float2(stbd ? 1.0 - r0.x : r0.x, 0.5 - r0.y * 0.5);
        float xs = stbd ? 0.999 - r1.x : r1.x;
        float2 uvNum = float2(xs * nd / 10.0, 1.0 - r1.y * 0.5);
        #if !RAYHITGROUPSHADER
        float2 gIx = ddx(uvIns), gIy = ddy(uvIns), gNx = ddx(uvNum), gNy = ddy(uvNum);
        #define MARKS_TEX(uv_, gx_, gy_) Tex.SampleGrad(TexSampler, uv_, gx_, gy_)
        #else
        #define MARKS_TEX(uv_, gx_, gy_) Tex.SampleLevel(TexSampler, uv_, 0)
        #endif
        if (Marks < 1.5 && all(r0 >= 0.0) && all(r0 <= 1.0))
        {
            float4 t = MARKS_TEX(uvIns, gIx, gIy); a = t.a; c = t.rgb;
        }
        if (all(r1 >= 0.0) && all(r1 <= 0.999))
        {
            float i = floor(xs * nd);
            float d = fmod(floor(SailNum / pow(10.0, nd - 1.0 - i) + 0.01), 10.0);
            float4 t = MARKS_TEX(float2((d + frac(xs * nd)) / 10.0, uvNum.y), gNx, gNy); a = t.a; c = t.rgb;
        }
        #undef MARKS_TEX
        if (s == 0) { mark = a; ink = c; }
        else through = a;
    }
}
// A faint weave and the panels' slight tone differences.
// One repeat is 40 mm. The albedo, warp mask, paired picks and thread normal
// use the same mip footprint on both faces and stay registered as the sail fills.
float3 yarn = float3(0.702, 0.5, 0.219);
float2 threadN = float2(0, 0);
if (Detail > 0.5 && Cloth < 0.5 && (Layout < 3.5 || furling || nylon))   // (cotton and film: their own maps, ClothN/ClothM)
{
    float2 clothUV = UV0 / 0.040;
    // No screen-space gradients on reflection rays. Leave the cloth at its mean.
    #if !RAYHITGROUPSHADER
        yarn = Texture2DSample(SailWeave, SailWeaveSampler, clothUV).rgb;
        threadN = Texture2DSample(SailNormal, SailNormalSampler, clothUV).xy * 2.0 - 1.0;
    #endif
}
float weave = 0.5 + 8.0 * (yarn.r - 0.702) - 2.4 * (yarn.b - 0.219);
float panel = frac(sin(floor(joinY / pw) * 12.9898) * 43758.5453);
if (nylon) panel = frac(sin((UV1.y > 0.74 ? 40.0 + floor(UV1.x * 7.0) : floor(UV0.y / pw)) * 12.9898) * 43758.5453);
float3 base = C.rgb;
if (Layout > 0.5 && Layout < 1.5)
{
    // The Sunfish's sail: bands of colour, from the foot up.
    int band = (int)floor(alongLeech / pw);
    float3 pal[6] = { float3(0.60, 0.04, 0.03), float3(0.75, 0.30, 0.02), float3(0.80, 0.62, 0.05), float3(0.05, 0.35, 0.10), float3(0.02, 0.12, 0.45), float3(0.80, 0.80, 0.78) };
    base = pal[band % 6];
}
else if (Layout > 1.5 && Layout < 2.5)
{
    // The Hobie 16's main and jib: wide panels of colour between white ones.
    int band = (int)floor(alongLeech / pw);
    float3 pal[4] = { float3(0.02, 0.10, 0.45), float3(0.80, 0.80, 0.78), float3(0.70, 0.08, 0.04), float3(0.85, 0.65, 0.05) };
    base = pal[band % 4];
}
// Fleet hero (the Sunfish's dinghy park): the coloured cloth's sun fade (the livery's SailFade). Reds go pink first, blues
// least; the head and the leech, rolled up outermost on the spars between sails, the most.
float sunfade = saturate(Fade * (0.7 + 0.4 * UV1.y + 0.25 * exp(-UV2.x / 0.5)));
float redness = saturate((base.r - max(base.g, base.b)) * 2.0), blueness = saturate((base.b - max(base.r, base.g)) * 2.0);
float dyed = 1.0 - step(0.6, min(base.r, min(base.g, base.b)));   // white panels age by the Dacron rules below
base = lerp(base, lerp(base, float3(0.86, 0.80, 0.76), 0.65), sunfade * saturate(0.6 + 0.4 * redness - 0.35 * blueness) * dyed);
float3 cloth = base * (0.97 + 0.03 * weave) * (0.985 + 0.03 * panel);
// Realism audit 7: each nylon panel its own dye lot, a few percent apart (the spinnaker read as one flat colour), and the
// coloured Dacron panels of the dinghies a little apart too.
float dyedCloth = 1.0 - step(0.6, min(base.r, min(base.g, base.b)));
cloth *= nylon ? 0.93 + 0.12 * panel : 1.0 + 0.04 * (panel - 0.5) * dyedCloth;
// Graphics G6: a club boat's Dacron is off-white and shows its age (round 7: "too white"). The leech and the head take the
// most sun and yellow first, each panel a little differently; the foot is greyed from the deck and from being flaked
// there; a few mildew specks low down. Only on the white cloth (the Sunfish and Hobie colours keep theirs).
float2 gp = UV0 / 0.6;
float2 gi = floor(gp);
float2 gf = frac(gp);
gf = gf * gf * (3.0 - 2.0 * gf);
float n00 = frac(sin(dot(gi, float2(127.1, 311.7))) * 43758.5);
float n10 = frac(sin(dot(gi + float2(1.0, 0.0), float2(127.1, 311.7))) * 43758.5);
float n01 = frac(sin(dot(gi + float2(0.0, 1.0), float2(127.1, 311.7))) * 43758.5);
float n11 = frac(sin(dot(gi + float2(1.0, 1.0), float2(127.1, 311.7))) * 43758.5);
float mott = lerp(lerp(n00, n10, gf.x), lerp(n01, n11, gf.x), gf.y);
float whiteish = saturate((min(base.r, min(base.g, base.b)) - 0.4) * 4.0);
float age = saturate(0.3 + 0.45 * exp(-UV2.x / 0.6) + 0.25 * UV1.y + 0.35 * (panel - 0.5) + 0.15 * (mott - 0.5));
float foot = (1.0 - smoothstep(0.05, 0.55 + 0.3 * mott, UV0.y)) * (0.6 + 0.4 * mott);
float2 sp = UV0 / 0.045;
float sr = frac(sin(dot(floor(sp), float2(41.3, 289.1))) * 15731.7);
// Texture loop, sailcloth (Tools/texloop/cards/sailcloth.json; docs/texloop-sailcloth/): with the boat's Age and Care set,
// the white cloth wears by two numbers. sTime (care can't undo it): the brightener goes, the sun yellows the cloth (most
// at the leech and head), the resin breaks (crinkle, matt) and repairs collect. sDirt (care removes it): dinge, tan
// clay smudges, foot grime, and on a dirty boat clusters of 1-4 mm mildew dots. Age unset (-1: the player's and AI
// boats) keeps the look from before, unchanged.
float sTime = 0.0, sDirt = 0.0, sTape = 0.0;
if (Age >= 0.0)
{
    //@SAIL_WEAR_SPLIT@
    cloth *= 1.0 + 0.10 * (1.0 - sTime) * whiteish;
    cloth *= 1.0 + float3(-0.012, -0.004, 0.02) * (1.0 - sTime) * whiteish;
    float yel = sTime * (0.45 + 0.55 * age);
    cloth *= lerp(float3(1.0, 1.0, 1.0), float3(1.0, 0.92, 0.76), 0.85 * yel * whiteish);
    float dinge = 0.22 * sDirt * whiteish;
    cloth = cloth * (1.0 - 0.22 * dinge) + float3(0.034, 0.027, 0.015) * dinge;
    // Tan smudges: two octaves of value noise turned off the cloth's axes (a lone octave reads as square blocks from the dock).
    float blot = 0.06;
    for (int ob = 0; ob < 2; ob++)
    {
        float2 bq = ob == 0 ? float2(0.866 * UV0.x - 0.5 * UV0.y, 0.5 * UV0.x + 0.866 * UV0.y) / 0.22 + float2(5.3, 1.7)
                            : float2(0.5 * UV0.x + 0.866 * UV0.y, -0.866 * UV0.x + 0.5 * UV0.y) / 0.08 + float2(2.9, 7.7);
        float2 bi = floor(bq), bf = frac(bq);
        bf = bf * bf * (3.0 - 2.0 * bf);
        float b00 = frac(sin(dot(bi, float2(269.5, 183.3))) * 43758.5), b10 = frac(sin(dot(bi + float2(1, 0), float2(269.5, 183.3))) * 43758.5);
        float b01 = frac(sin(dot(bi + float2(0, 1), float2(269.5, 183.3))) * 43758.5), b11 = frac(sin(dot(bi + float2(1, 1), float2(269.5, 183.3))) * 43758.5);
        blot += (ob == 0 ? 0.72f : 0.28f) * lerp(lerp(b00, b10, bf.x), lerp(b01, b11, bf.x), bf.y);
    }
    float smudge = smoothstep(0.66 - 0.3 * sDirt, 0.88 - 0.15 * sDirt, blot) * sDirt * (0.5 + 0.5 * (1.0 - smoothstep(0.3, 2.0, UV0.y)));
    cloth *= lerp(float3(1.0, 1.0, 1.0), float3(0.84, 0.81, 0.72), 0.9 * smudge * whiteish);
    cloth *= lerp(float3(1.0, 1.0, 1.0), float3(0.80, 0.76, 0.66), saturate(foot * 0.45 * sDirt) * whiteish);
    // Mildew: a 1.2 cm speck grid, each dot jittered in its cell and its own size, thinned by a slow cluster noise.
    float mil = smoothstep(0.5, 0.95, sDirt);
    float2 fq = UV0 / 0.012, fi = floor(fq);
    float fr = frac(sin(dot(fi, float2(41.3, 289.1))) * 15731.7);
    float2 fj = float2(frac(sin(dot(fi, float2(12.7, 77.3))) * 43758.5), frac(sin(dot(fi, float2(63.1, 21.9))) * 43758.5)) - 0.5;
    float fin = step(length(frac(fq) - 0.5 - 0.6 * fj), 0.08 + (fr - 0.8));
    float2 cq = UV0 / 0.18 + float2(9.1, 4.4);
    float2 ci = floor(cq), cf = frac(cq);
    cf = cf * cf * (3.0 - 2.0 * cf);
    float c00 = frac(sin(dot(ci, float2(269.5, 183.3))) * 43758.5), c10 = frac(sin(dot(ci + float2(1, 0), float2(269.5, 183.3))) * 43758.5);
    float c01 = frac(sin(dot(ci + float2(0, 1), float2(269.5, 183.3))) * 43758.5), c11 = frac(sin(dot(ci + float2(1, 1), float2(269.5, 183.3))) * 43758.5);
    float clus = lerp(lerp(c00, c10, cf.x), lerp(c01, c11, cf.x), cf.y);
    float speckM = step(1.0 - 0.2 * mil * smoothstep(0.6, 0.9, clus), fr) * (1.0 - smoothstep(0.0, 0.8 + 2.2 * sDirt, UV0.y)) * fin * whiteish;
    cloth = lerp(cloth, cloth * 0.45 * 0.7 + float3(0.006, 0.0066, 0.0045), speckM);
    // Sail tape: a few white rectangles (10 x 7 cm) on a used sail, glossier than the cloth.
    float2 tq = UV0 / float2(1.1, 0.9), ti = floor(tq), tf = frac(tq);
    float th = frac(sin(dot(ti, float2(17.3, 91.1))) * 43758.5);
    sTape = step(th, 0.22 * sTime * (0.4 + sDirt)) * step(abs(tf.x - 0.5), 0.06) * step(abs(tf.y - 0.45), 0.04) * whiteish;
    cloth = lerp(cloth, C.rgb * 1.12, sTape);
}
else
{
    cloth *= lerp(float3(1.0, 1.0, 1.0), float3(1.0, 0.95, 0.83), age * 0.6 * whiteish);
    cloth *= lerp(float3(1.0, 1.0, 1.0), float3(0.80, 0.78, 0.72), saturate(foot * 0.5) * whiteish);
    float speck = step(0.993, sr) * (1.0 - smoothstep(0.0, 2.5, UV0.y)) * step(length(frac(sp) - 0.5), 0.3);
    // The rolled membrane has far less exposed cloth for mildew to collect on.
    cloth *= 1.0 - (furling ? 0.035f : 0.35f) * speck * whiteish;
}
float fibre = 0.0;
if (Layout > 3.5 && Layout < 4.5)
{
    // Three families of fibre paths, each fanning from a corner (clew, head, tack) in metres, so they crowd where the
    // loads gather: a tow every 0.035 rad, 2.4 cm wide (a bundle of fibres, what reads from the deck and beyond), fading away from
    // its corner. Every fourth path is aramid (gold).
    float2 q[3] = { float2(UV2.x, UV0.y), float2(UV0.x, (1.0 - UV1.y) * Height), UV0 };
    float reach[3] = { 0.75, 0.55, 0.45 };
    float aramid = 0.0;
    for (int f = 0; f < 3; f++)
    {
        // As on the bluewater membrane, resolve three tows in a bundle at
        // arm's length and integrate coverage as the lanes become subpixel.
        float r = max(length(q[f]), 0.001);
        float ang = atan2(q[f].y, max(q[f].x, 0.001));
        float spacing = 0.035 * r;
        float bend = (f == 1 ? -0.15 : 0.18) * sin(ang * 2.0) * r / Height;
        float lane = (ang + bend) / 0.035;
        float d = abs(frac(lane + 0.5) - 0.5) * spacing;
        float tow = 1.0 - smoothstep(.0017, .0027, min(d, abs(d - .007)));
        float band = (1.0 - smoothstep(.012 - px, .012 + px, d)) * saturate(.012 / px);
        float closeK = Detail > 0.5 ? 1.0 - smoothstep(.0009,.003,px) : 0.0;
        float resolved = smoothstep(1.0, 3.5, spacing / px);
        float coverage = lerp(saturate(.018 / spacing), lerp(band, tow, closeK), resolved);
        float strand = coverage * (1.0 - smoothstep(0.2, reach[f], r / Height));
        fibre = max(fibre, strand);
        float gold = step(fmod(abs(round(lane)), 4.0), 0.5);
        aramid = max(aramid, strand * lerp(0.25, gold, resolved));
    }
    // The scrim under the film: a faint diamond grid every 12 cm.
    float2 g = float2(UV0.x * 0.866 + UV0.y * 0.5, UV0.x * 0.866 - UV0.y * 0.5) / 0.12;
    float scrim = max(1.0 - smoothstep(0.02, 0.06, abs(frac(g.x) - 0.5) * 2.0 - 0.9), 1.0 - smoothstep(0.02, 0.06, abs(frac(g.y) - 0.5) * 2.0 - 0.9));
    scrim = lerp(0.14, scrim, 1.0 - smoothstep(.003, .025, px));
    cloth = base * (1.0 + 0.06 * scrim) * (0.97 + 0.03 * panel);
    cloth = lerp(cloth, lerp(base * 3.0 + 0.04, float3(0.45, 0.32, 0.11), aramid), fibre * 0.6);
}
// Boat fidelity 4 (Detail: High and Ultra; Medium and Low keep the lines above): what a sailmaker's sail carries.
// Seams that hold a minimum width on screen (Depth: cm to the camera, a pixel is about 1.25e-5 Depth metres), with the
// overlap's edge line and two rows of zigzag stitching; tabling on the luff, leech and foot; layered reinforcement
// patches at the tack, clew and head; batten pocket stitching with the elastic end at the leech; each extra layer of
// cloth darker against the light and a step in the surface at each patch edge.
float layers = 0.0, stitch = 0.0, edgeLine = 0.0, ndu = 0.0, ndv = 0.0;
float holes = 0.0, threadCore = 0.0, eye = 0.0;
float bundle = 0.0, guard = 0.0, stripe = 0.0, webbing = 0.0, flap = 0.0;
if (furling)
{
    // Draft marks, interrupted before the edge bindings. Acrylic UV cover at the
    // exposed edge (leech and foot on the foil, clew outside the mast on the main).
    float markDist = abs(frac(UV1.y * 6.0 + 0.5) - 0.5) * Height / 6.0;
    stripe = (1.0 - smoothstep(0.027 - px, 0.027 + px, markDist)) * step(0.10, UV1.y)
           * step(UV1.y, 0.58) * smoothstep(0.16, 0.20, min(UV2.x, UV0.x));
    float cover = FullBattens > 0.5 ? UV2.x + 0.30 * UV0.y - 2.18 : min(UV2.x - 0.39, UV0.y - 0.51);
    guard = 1.0 - smoothstep(-px, px, cover);
    edgeLine = (1.0 - smoothstep(0.0, max(0.004, px), abs(cover))) * saturate(0.004 / px);
    stitch = (1.0 - smoothstep(0.0004, 0.001, abs(cover + 0.008))) * (1.0 - smoothstep(0.0006, 0.002, px));
    layers += guard;
}
if (Detail > 0.5)
{
    float fineK = 1.0 - smoothstep(0.0006, 0.002, px);
    float edgeK = saturate(0.002 / px);
    float selvedge = 1.0 - smoothstep(0.0, max(0.002, px), abs(seamDist - lap));
    edgeLine = max(edgeLine, selvedge * edgeK);
    // Two mirrored zigzags, with a narrow groove under each raised thread.
    float zig = abs(frac(seamAlong / 0.009) - 0.5) * 2.0;
    // Narrow parallel rows of straight stitches in the J's folded seam.
    if (cotton) zig = 0.45 + 0.06 * sin(seamAlong * 810.0);
    float needle = seamDist - (lap - 0.007 + zig * 0.004);
    if (Layout < 3.5 || nylon || furling)
    {
        float side = sign(joinY - round(joinY / pw) * pw);
        float lineK = (1.0 - smoothstep(0.00033, 0.00093, abs(needle))) * fineK;
        stitch = max(stitch, lineK);
        // Thread crest and the recess where the needle turns at each vertex.
        threadCore = (1.0 - smoothstep(0.00010, 0.00038, abs(needle))) * fineK;
        float2 entry = float2((zig - round(zig)) * 0.0045, seamDist - lap + 0.007 - round(zig) * 0.004);
        if (cotton) entry = float2((frac(seamAlong / .006 + .5) - .5) * .006, needle);
        holes = (1.0 - smoothstep(0.00027, 0.00083, length(entry))) * fineK;
        float curveN = clamp(needle / 0.00055, -1.0, 1.0) * lineK;
        float seamSlope = side * (0.19 * selvedge * edgeK - 0.34 * curveN);
        ndu += cotton ? seamSlope : 0.28 * sign(frac(seamAlong / 0.009) - 0.5) * curveN;
        ndv += cotton ? 0.0 : seamSlope;
    }
    // Tabling: 25 mm on the luff, 40 on the leech, 30 on the foot, a stitch line near its inner edge.
    float dl = UV0.x, df = UV0.y, dk = UV2.x;
    float tab = max(max(1.0 - smoothstep(0.025 - px, 0.025 + px, dl), 1.0 - smoothstep(0.040 - px, 0.040 + px, dk)), 1.0 - smoothstep(0.030 - px, 0.030 + px, df));
    float tabStitch = max(max(1.0 - smoothstep(0.0004, 0.0010, abs(dl - 0.019)), 1.0 - smoothstep(0.0004, 0.0010, abs(dk - 0.033))), 1.0 - smoothstep(0.0004, 0.0010, abs(df - 0.024)));
    stitch = max(stitch, tabStitch * fineK);
    layers += tab;
    // Corner patches: three layers each, scaled with the sail (the J/22 main is 7.6 m), as rings round the corner.
    float sc = clamp(Height / 7.6, 0.4, 3.0);
    float headY = (1.0 - UV1.y) * Height;
    // Cut panels, not circles: an octagonal distance gives each layer straight edges at 45-degree steps.
    float2 qT = float2(dl, df), qC = float2(dk, df), qH = float2(min(dl, dk), headY);
    float rT = max(max(qT.x, qT.y), 0.78 * (qT.x + qT.y)), rC = max(max(qC.x, qC.y), 0.78 * (qC.x + qC.y)), rH = max(max(qH.x, qH.y), 0.78 * (qH.x + qH.y));
    float3 LT = float3(0.34, 0.24, 0.14) * sc, LC = float3(0.44, 0.31, 0.19) * sc, LH = float3(0.36, 0.25, 0.15) * sc;
    for (int p = 0; p < 3; p++)
    {
        float lt = LT[p], lc = LC[p], lh = LH[p];
        layers += (1.0 - smoothstep(lt - px, lt + px, rT)) + (1.0 - smoothstep(lc - px, lc + px, rC)) + (1.0 - smoothstep(lh - px, lh + px, rH));
        float e = max(max(1.0 - smoothstep(0.0, max(0.0015, px), abs(rT - lt)), 1.0 - smoothstep(0.0, max(0.0015, px), abs(rC - lc))), 1.0 - smoothstep(0.0, max(0.0015, px), abs(rH - lh)));
        edgeLine = max(edgeLine, e * fineK);
        stitch = max(stitch, max(max(1.0 - smoothstep(0.0004, 0.0010, abs(rT - lt + 0.006)), 1.0 - smoothstep(0.0004, 0.0010, abs(rC - lc + 0.006))), 1.0 - smoothstep(0.0004, 0.0010, abs(rH - lh + 0.006))) * fineK);
        // The patch's edge is a step in the cloth (0.3 mm): a ridge in the normal across each ring.
        float gT = exp(-pow((rT - lt) / 0.002, 2.0)), gC = exp(-pow((rC - lc) / 0.002, 2.0));
        ndu += 0.06 * (gT * dl / max(rT, 1e-3) - gC * dk / max(rC, 1e-3));
        ndv += 0.06 * (gT * df / max(rT, 1e-3) + gC * df / max(rC, 1e-3));
    }
    // Woven straps radiate into the patch stack. Keep the outer stitch just
    // inside each binding. The three corners have different included angles.
    float2 rays[3] = { qT, qC, float2(dl, headY) };
    for (int f = 0; f < 3; f++)
    {
        float2 ray = rays[f];
        float r = max(length(ray), 0.001);
        float ang = atan2(ray.x, ray.y + 0.001);
        float stepA = f == 2 ? 0.11f : 0.32f;
        float strapD = abs(frac(ang / stepA) - 0.5) * stepA * r - min(0.032, 0.015 * sc);
        float endD = r - sc * (f == 1 ? 0.39f : 0.29f);
        float outline = max(strapD, endD);
        float strap = 1.0 - smoothstep(-px, px, outline);
        webbing = max(webbing, strap);
        edgeLine = max(edgeLine, edgeK * (1.0 - smoothstep(0.0, max(px, 0.002), abs(outline))));
        stitch = max(stitch, fineK * (1.0 - smoothstep(0.00035, 0.0009, abs(outline + 0.005 + 0.0015 * cos(r * 800.0)))));
        if (furling)
        {
            // Shallow curved load paths buried between the two taffeta faces.
            // Resolve three tows in each bundle up close, then integrate their
            // coverage as one band and finally as a continuous membrane.
            // The strongest fibers run up to the head. The clew fan sweeps
            // into them, with lighter, more closely spaced tows from the tack.
            float da = f == 2 ? 0.0078f : (f == 1 ? 0.021f : 0.016f);
            float period = da * r;
            float curve = sin(ang * 2.5) * (f == 2 ? -0.085f : 0.28f);
            float lane = (ang + curve * r / Height) / da;
            // Change the spacing smoothly along each fan, in material space.
            lane += 0.23 * sin(lane * 1.07) + 0.09 * sin(lane * 2.38);
            float load = f == 2 ? 0.87f : (f == 1 ? 0.62f : 0.31f);
            load *= (0.78 + 0.22 * cos(round(lane) * 1.39)) * (1.0 - 0.87 * smoothstep(0.34, 1.26, ang));
            float dist = abs(frac(lane + 0.5) - 0.5) * period;
            float band = (1.0 - smoothstep(0.010 - px, 0.010 + px, dist)) * saturate(0.016 / px);
            float tow = 1.0 - smoothstep(0.0012, 0.0023, min(dist, abs(dist - 0.006)));
            band = lerp(band, tow, fineK);
            float density = saturate(0.012 / max(period, 0.001));
            float falloff = load * (1.0 - smoothstep(0.31, 0.97, r / Height));
            bundle = max(bundle, falloff * lerp(density, band, smoothstep(1.0, 3.5, period / px)));
        }
    }
    // The reef bands and their stitched eye patches follow the sail's rest coordinates.
    // Five eyes on the trailer-sailer. The J's two bands carry eyes every 90 cm.
    if ((weekender || cotton) && Battens > 0.5)
    {
        float dyReef = cotton ? min(abs(df - 3.6), abs(df - 7.2)) : abs(df - Height * .20);
        float halfBand = cotton ? .085 : .033;
        float row = 1.0 - smoothstep(halfBand-px, halfBand+px, dyReef);
        float dxReef = cotton ? abs(frac(dl / .90 + .5) - .5) * .90
                               : abs(frac(UV1.x * 6.0 + .5) - .5) * (dl + dk) / 6.0;
        float eyeR = cotton ? .021 : .009;
        float ringD = length(float2(dxReef, dyReef));
        float pad = (1.0 - smoothstep(3.6*eyeR-px, 3.6*eyeR+px, ringD)) * step(.1, min(dl,dk));
        layers += row + pad;
        eye = pad * (1.0 - smoothstep(eyeR-px,eyeR+px,ringD)) * saturate(eyeR/px);
        stitch = max(stitch, fineK * (1.0 - smoothstep(.0003,.001,abs(dyReef - halfBand + .005))));
        edgeLine = max(edgeLine, edgeK * (1.0 - smoothstep(.001,.003,abs(dyReef-halfBand))));
    }
    // Pockets are sewn over the corner tapes.
    webbing *= 1.0 - batten;
    layers += webbing;
    // Rounded insert, doubled cover flap and a transverse bar tack at each stop.
    float along = furling ? df : dl;
    float capD = min(dk, stop);
    flap = batten * (1.0 - smoothstep(0.125 - px, 0.125 + px, capD));
    float sides = abs(pocketD + 0.006 + 0.0017 * cos(along * 740.0));
    float bar = abs(capD - 0.112);
    float crossThread = abs(bar - 0.003 * abs(sin(across * 1200.0)));
    stitch = max(stitch, fineK * batten * (1.0 - smoothstep(0.0004, 0.001, min(sides, crossThread))));
    edgeLine = max(edgeLine, edgeK * batten * (1.0 - smoothstep(0.0, max(px, 0.004), min(abs(pocketD), bar))));
    float shoulder = across / ribWidth;
    float ridge = -0.53 * shoulder * exp(-4.0 * shoulder * shoulder) * batten * saturate(ribWidth / px);
    if (furling) ndu += ridge;
    else ndv += ridge;
    layers += (furling ? 0.45f : 1.0f) * batten + flap;
}
// Sails look: a keelboat jib's clear vinyl window, low on the sail ahead of the clew (Window 1): see-through (M_SailCloth's
// opacity mask, JIB_WINDOW_MASK), its few drawn pixels the vinyl's gloss, with a stitched border; against the light it
// lets more through than the cloth.
//@JIB_WINDOW@
// (A nylon or dyed seam's overlap, two layers of colour, reads darker than a white Dacron one: realism audit 7.)
float3 Nf = normalize(VN) * (Face >= 0.0 ? 1.0f : -1.0f);
float backLight = saturate(-dot(Nf, SunDir));
float seamDark = nylon ? 0.28 : lerp(0.12, 0.22, dyedCloth);
if (furling) seamDark = lerp(-0.18, 0.15, backLight);
if (cotton) seamDark = lerp(.09, .21, backLight);
float3 col = cloth * (1.0 - seamDark * seam) * (1.0 - (0.038 + 0.045 * backLight) * min(layers, 4.0));
col = lerp(col, base * (1.025 - backLight * 0.17), 0.82 * batten);
col *= 1.0 - 0.09 * flap - 0.1 * webbing;
col = lerp(col, float3(.13,.098,.063), eye);
if (furling)
{
    col *= 1.0 - bundle * (0.09 + 0.39 * backLight) * saturate(1.0 - layers);
    col *= lerp(float3(1,1,1), float3(0.95, 0.88, 0.74), guard);
    col *= lerp(float3(1,1,1), float3(0.18, 0.23, 0.29), stripe * (0.48 + 0.52 * backLight));
    // A split pennant on the main and a small maker's tab at either clew.
    // Separate from the sail cut so other boats can keep their own insignia.
    if (Pennant > 0.5)
    {
        float2 badge = float2(abs(UV0.x - 0.42 * (UV0.x + UV2.x)), (UV1.y - 0.756) * Height);
        float2 tabUV = float2(abs(UV2.x - 0.37), UV0.y - 0.34);
        float2 dx = float2(badge.x, tabUV.x * 8.0);
        float2 dy = float2(badge.y, tabUV.y * 8.0);
        float2 sd = max(abs(dx - 0.33 - 0.69 * dy) - 0.118, abs(dy) - 0.46);
        sd = min(sd, max(abs(dx - 0.115 - 0.69 * dy) - 0.050, abs(dy - 0.19) - 0.27));
        float2 aa = px * float2(1.0, 8.0);
        float2 printK = 1.0 - smoothstep(-aa, aa, sd);
        float emblem = printK.x * FullBattens;
        ink = lerp(ink, float3(0.008, 0.048, 0.125), emblem);
        ink = lerp(ink, float3(0.48, 0.026, 0.014), printK.y);
        mark = max(mark, max(emblem, printK.y));
    }
}
// The J's main carries a sewn bolt rope on the luff and foot.
if (cotton && Detail > .5)
{
    float edge = Battens > .5 ? min(UV0.x, UV0.y) : UV0.x;
    float rope = 1.0 - smoothstep(.016 - px, .016 + px, edge);
    float ridge = (edge / .008 - 1.0) * rope * saturate(.008 / px);
    ndu += UV0.x <= UV0.y || Battens < .5 ? ridge : 0.0;
    ndv += UV0.x > UV0.y && Battens > .5 ? ridge : 0.0;
    col *= lerp(float3(1,1,1),float3(.66,.56,.43),rope);
    layers += rope;
}
// docs/sail-window/ (Detail): the drawn pixels are the film itself, its Fresnel mirror and its haze in proportion (the
// mask drew them with that chance), metallic for the mirror's share; the film's edge runs under the cloth, sewn with two
// straight rows, a double layer there. Medium: the flat milky veil.
float winMetal = 0.0;
if (Detail > 0.5 && Window > 0.5)
{
    float cosW = abs(dot(normalize(VN), normalize(CamV)));
    float fresW = 0.045 + 0.955 * pow(1.0 - cosW, 5.0);
    winMetal = win * fresW / (fresW + 0.04);
    col = lerp(col, float3(0.86, 0.87, 0.85), win * (1.0 - mark));
    col *= 1.0 - 0.06 * winEdge;
    float pxW = max(Depth, 1.0) * 1.25e-5, fineW = 1.0 - smoothstep(0.0006, 0.002, pxW);
    stitch = max(stitch, max(1.0 - smoothstep(0.0004, 0.0010, abs(winSdf - 0.006)), 1.0 - smoothstep(0.0004, 0.0010, abs(winSdf - 0.015))) * fineW * (1.0 - win));
}
else
{
    col = lerp(col, float3(0.42, 0.44, 0.45), 0.85 * win * (1.0 - mark));   // (the dithered pixels left: the vinyl's milky haze, glossy)
    col *= 1.0 - 0.25 * winEdge;
}
Metal = winMetal;
col *= 1.0 - 0.21 * edgeLine - (0.35 * stitch - 0.29 * threadCore + 0.27 * holes) * (1.0 - mark);
col = lerp(col, ink, mark);
float fwd = pow(saturate(dot(-normalize(CamV), normalize(SunDir))), 6.0);
float showThrough = (0.18 + 0.32 * fwd) * through;
Transmit = base * Translucency * (1.0 + 1.1 * fwd) * (1.0 - 0.55 * seam) * (1.0 - (furling ? 0.54f : 0.75f) * batten) * (1.0 - 0.9 * mark) * (1.0 - showThrough)
    * (Layout > 3.5 && Layout < 4.5 ? 0.3 * (1.0 - 0.8 * fibre) : 1.0)
    * (1.0 - 0.16 * (yarn.b - 0.219)) * pow(0.5, min(layers, 5.0)) * (1.0 - 0.5 * stitch) * (1.0 - 0.4 * edgeLine) * (1.0 + 0.6 * win)
    // docs/sail-window/ (Detail): the film's drawn pixels are its mirror and haze, not lit cloth; the overlap band is cloth
    // over film, which passes about 90% (Medium: half, as before).
    * (Detail > 0.5 ? (1.0 - win) * (1.0 - 0.12 * winEdge) : 1.0 - 0.5 * winEdge);
// The draft: cloth turning away from the eye darkens (Dacron is a matte weave under its resin: little light comes back at a
// grazing look), so the sail's belly, its twist and the roll of its leech read in flat light too; it had read as one
// chalky sheet. The far side's number also shows a trace in the cloth seen from the lit side, as a weave does.
Transmit *= (1.0 - 0.73 * bundle) * (1.0 - 0.87 * stripe) * (1.0 - 0.16 * (yarn.b - 0.219));
float facingV = saturate(dot(Nf, normalize(CamV)));
// pc/sail-draft (realism audit 1023 item 6): stronger at a grazing look (0.74 had left a white sail's belly nearly even
// in flat light), and the sky's shape: an overcast is about three times brighter at the zenith than at the horizon, and
// the water under it darker still, so cloth tilted up (a spinnaker's shoulders, the windward face of a heeled main) reads
// lighter and cloth tilted down (her lee face, a spinnaker's foot) darker. Compared with Commons photos of white sails and
// a spinnaker under an overcast (local only, Data/Reference/raw/sails): the shape there is a gentle gradient, not shading.
col *= lerp(0.64, 1.0, sqrt(facingV));
col *= lerp(0.78, 1.04, saturate(0.55 + 0.75 * Nf.z));
// The belly seen from its hollow side (windward) sees less of the sky: the sail itself hides it. The cloth's curvature
// toward the eye from the normal's change on screen (positive here: a hollow; the camera vector points to the eye), its occlusion strongest mid-chord: about an
// eighth of the sky gone at the deepest point of a belly of 3 m radius on a 2.5 m chord (a cylinder's view factor).
// (No screen derivatives in a ray-tracing hit shader: the traced sail keeps the rest of the look.)
float hollow = 0.0, creaseV = 0.0, creaseR = 0.0;
#if !RAYHITGROUPSHADER
float3 dpx = ddx(WP) * 0.01, dpy = ddy(WP) * 0.01;
float kc = (dot(ddx(Nf), dpx) + dot(ddy(Nf), dpy)) / max(dot(dpx, dpx) + dot(dpy, dpy), 1e-8);
// docs/sail-edge-speckle/: none of it where the cloth turns edge-on to the eye. There a pixel's footprint runs a long way
// across the surface, so ddx/ddy of the normal span the curve past the silhouette and kc is noise: it darkened single
// pixels along every leech against the sky (the speckled edge, with every AA mode: TAA, TSR and SMAA only smeared it).
float edgeOn = smoothstep(0.08, 0.25, facingV);
hollow = saturate(kc / 0.45) * 4.0 * UV1.x * (1.0 - UV1.x) * (1.0 - smoothstep(0.75, 1.0, UV1.y)) * edgeOn;
// Ultra audit item 5 (docs/sail-cloth-shading): the wrinkles #308 put in the cloth's geometry (a few mm over a few cm:
// curvatures of tens per metre, far past the belly's under one) shaded as cloth is: a fold's valley sees less of the sky
// and darkens, its ridge catches a little more. Gated past 2 /m so the belly (hollow, above) is left alone.
if (Detail > 0.5)
{
    creaseV = smoothstep(2.0, 12.0, kc) * edgeOn;
    creaseR = smoothstep(2.0, 12.0, -kc) * edgeOn;
}
#endif
col *= 1.0 - 0.16 * hollow;
col *= (1.0 - 0.25 * creaseV) * (1.0 + 0.06 * creaseR);
col *= 1.0 - 0.06 * through * (1.0 - mark);
// Graphics G6: the creases a used sail carries (a height field in metres, its slopes into the normal): fold lines from
// flaking, roughly parallel to the foot every 0.75 m (each its own strength along the chord); stress wrinkles fanning
// from the clew; the seams' pucker. The vinyl of the number and insignia is glossier than the Dacron.
float dhdu = 0.0, dhdv = 0.0;
float yk = UV0.y / 0.75;
float k = floor(yk + 0.5);
float jit = frac(sin(k * 91.7) * 4375.5) - 0.5;
float dy = (yk - k - 0.2 * jit) * 0.75;
float strength = 0.0018 * (0.35 + 0.65 * (0.5 + 0.5 * sin(UV0.x * 1.7 + k * 2.3))) * (frac(k * 0.5) > 0.25 ? 1.0 : -0.7) * (1.0 - batten);
if (furling) strength *= 0.12;  // rolled up between uses
float w = 0.014;
dhdv += strength * (-2.0 * dy / (w * w)) * exp(-dy * dy / (w * w));
float ca = UV2.x, cb = UV0.y;
float cr2 = max(ca * ca + cb * cb, 1e-3);
float cth = atan2(cb, max(ca, 1e-3));
// (A handful of creases, unevenly spaced, each its own strength, sharp and gone within half a metre: 34 even rays fading
// over 0.7 m read as a starburst from the helm.) Crease height camp x amp x ((1 + cos ph) / 2)^4, zero between creases,
// so a crease's strength can change there without a step.
float camp = 0.0012 * exp(-sqrt(cr2) / 0.4) * step(Layout, 0.5);
float ph = 9.0 * cth + 0.9 * sin(3.1 * cth + 1.3);
float dph = 9.0 + 0.9 * 3.1 * cos(3.1 * cth + 1.3);
float crk = floor((ph + 3.14159265) / 6.2831853);
float amp = 0.25 + 0.75 * frac(sin(crk * 12.9898 + 4.1) * 43758.5453);
float hc = 0.5 + 0.5 * cos(ph);
float dth = camp * amp * 4.0 * hc * hc * hc * (-0.5 * sin(ph)) * dph * 3.0;
dhdu += dth * (cb / cr2);      // UV2.x runs from the leech toward the luff: d/du = -d/da
dhdv += dth * (ca / cr2);
float pucker = (1.0 - smoothstep(0.01, 0.05, seamDist)) * 0.0005;
dhdu += pucker * 55.0 * cos(UV0.x * 55.0);
// Ultra audit item 5, the shading half (docs/sail-cloth-shading; Detail: High and Ultra). What close-up Dacron carries:
// - crinkle: the resin's fine broken creases from use (Nov 7, docs/sail-crinkle/: Bean, from the Sunfish's helm, "crumpled
//   paper"). A used sail is not crinkled all over: most of the cloth is smooth and the creases run in patches, each a
//   narrow fold line with flat cloth between. Patches: a slow value noise (40 cm cells) over a threshold that follows
//   the sail's age (about a fifth of a cared-for new sail, a third at the default, two thirds of an old one). Lines: the
//   0.5 contours of two octaves of value noise (3 and 1.2 cm cells, turned off the cloth's axes and bent by a slow warp)
//   drawn as a Gaussian fold a tenth of a cell wide, up to about 5 deg of slope at the default age; the old ridged
//   field (a tent in every cell, every cell a dent) read as hammered metal. An octave fades where its fold falls under about two pixels;
// - the weave: a 0.6 mm plain weave in the normal, only where a pixel is under about 0.3 mm (the cloth at arm's reach).
// Both are slopes in the normal, nothing finer than the pixel (px: metres a pixel at this depth).
float crinkle = 0.0;
if (Detail > 0.5 && Layout < 3.5)
{
    float pxC = max(Depth, 1.0) * 1.25e-5;
    float ageC = Age >= 0.0 ? sTime : 0.5f;   // texture loop: the resin breaks with use and years, which care can't undo
    float2 qp = UV0 / 0.4 + float2(3.7, 1.9);
    float2 qpi = floor(qp), qpf = frac(qp), spm = qpf * qpf * (3.0 - 2.0 * qpf);
    float p00 = frac(sin(dot(qpi, float2(269.5, 183.3))) * 43758.5), p10 = frac(sin(dot(qpi + float2(1, 0), float2(269.5, 183.3))) * 43758.5);
    float p01 = frac(sin(dot(qpi + float2(0, 1), float2(269.5, 183.3))) * 43758.5), p11 = frac(sin(dot(qpi + float2(1, 1), float2(269.5, 183.3))) * 43758.5);
    float patch = lerp(lerp(p00, p10, spm.x), lerp(p01, p11, spm.x), spm.y);
    float thC = 0.78 - 0.40 * ageC;   // patches over about a fifth of a new sail, a third at the default, two thirds of an old one
    float cover = smoothstep(thC - 0.12, thC + 0.12, patch) * (Age >= 0.0 ? saturate(sTime * 5.0) : 1.0f);   // none on a new sail
    cover *= Cloth > 0.5 ? 0.0f : 1.0f;   // J-Class 15: cotton has no resin to break (its weave is the map's, below)
    float sAmp = 0.08 * (0.5 + ageC);   // the fold's peak slope (radians): 3.9 deg at the default age, 6 at an old sail's (0.11 still read embossed in a patch)
    float wd = 0.045;                    // the fold's half width in noise units: under a tenth of a cell (0.06 read as rounded bumps)
    float2 cg = float2(0.0, 0.0);
    float scales[2] = { 0.03, 0.012 };
    if (cover > 0.0)
    for (int o = 0; o < 2; o++)
    {
        float sC = scales[o];
        float fadeC = 1.0 - smoothstep(0.08 * sC, 0.2 * sC, pxC);   // a fold about a tenth of its cell wide: gone under two pixels
        if (fadeC <= 0.0) continue;
        // Turned off the cloth's axes (a different angle each octave) and bent by a slow warp, or the lines follow a grid;
        // the warp's own slope is left out of the gradient (it is a quarter of the cell's at most).
        float ca0 = o == 0 ? 0.8290 : 0.2588, sa0 = o == 0 ? 0.5592 : 0.9659;   // 34 and 75 deg
        float2 q = float2(ca0 * UV0.x - sa0 * UV0.y, sa0 * UV0.x + ca0 * UV0.y) / sC + o * 7.31;
        q += 0.4 * float2(sin(q.y * 0.61 + 1.3), sin(q.x * 0.53 + 2.1));
        float2 qi = floor(q), qf = frac(q);
        float2 sm = qf * qf * (3.0 - 2.0 * qf), dsm = 6.0 * qf * (1.0 - qf);
        float a00 = frac(sin(dot(qi, float2(127.1, 311.7))) * 43758.5), a10 = frac(sin(dot(qi + float2(1, 0), float2(127.1, 311.7))) * 43758.5);
        float a01 = frac(sin(dot(qi + float2(0, 1), float2(127.1, 311.7))) * 43758.5), a11 = frac(sin(dot(qi + float2(1, 1), float2(127.1, 311.7))) * 43758.5);
        float n = lerp(lerp(a00, a10, sm.x), lerp(a01, a11, sm.x), sm.y);
        float2 dq = float2(lerp(a10 - a00, a11 - a01, sm.y) * dsm.x, lerp(a01 - a00, a11 - a10, sm.x) * dsm.y);
        float2 dn = float2(ca0 * dq.x + sa0 * dq.y, -sa0 * dq.x + ca0 * dq.y);   // back to the cloth's axes
        // The fold: height exp(-x^2 / wd^2) across the 0.5 contour, x the noise's distance from it; its slope along the
        // noise's gradient direction (unit: the fold's slope is set by sAmp, not by how steep the noise happens to be).
        float x = n - 0.5;
        float h = exp(-x * x / (wd * wd));
        float2 unitN = dn / max(length(dn), 1e-4);
        float foldS = cover * fadeC * (o == 0 ? 1.0 : 0.6) * sAmp * (-2.0 * x / wd) * h;
        cg += foldS * unitN;
        crinkle = max(crinkle, cover * fadeC * h);
    }
    dhdu += cg.x;
    dhdv += cg.y;
    // J-Class 15 (Cloth 1): Egyptian cotton duck (T_JClass_Cotton, a 40 mm tile of 26 warp by 20 weft threads a centimetre
    // whose yarns thicken and thin: Tools/shipkit/jclass/textures.py), in UV0 metres, fading out from 1 to 4 m as her slice 11
    // card has it (the mips average the weave first). M: R the gaps between the yarns (dirt sits there), G the yarn's tone.
    float ckF = cotton ? 1.0 - smoothstep(100.0f, 400.0f, Depth) : 0.0f;
    if (ckF > 0.0)
    {
        SamplerState CS = View.MaterialTextureBilinearWrapedSampler;
        float2 cuv = UV0 / 0.04;
        float4 cn = Texture2DSample(ClothN, CS, cuv), cm = Texture2DSample(ClothM, CS, cuv);
        dhdu -= (cn.x * 2.0 - 1.0) * 0.8 * ckF;
        dhdv -= (cn.y * 2.0 - 1.0) * 0.8 * ckF;
        col *= lerp(1.0, 0.97 + 0.06 * cm.g, ckF);
        col *= 1.0 - ckF * cm.r * (0.06 + 0.25 * sDirt);
    }
}
float relief = (1.0 - win) * (1.0 - mark) * (furling ? 0.82f : 0.90f);
NormalTS = normalize(float3(relief * threadN - float2(dhdu + ndu, dhdv + ndv), 1.0));
// The resin cracks along a fold: the line reads a shade darker and rougher than the sheen around it.
float fold = exp(-dy * dy / (w * w)) * abs(strength) / 0.0018;
col *= 1.0 - 0.05 * fold * whiteish * (1.0 - mark);
// Satin sheen on the resin finish breaks up across alternating warp/weft,
// with flatter glossy bonded laps and matte woven bindings and UV covers.
float resin = cotton ? R : R + 0.10 * (yarn.g - 0.5) + 0.04 * (yarn.b - 0.219) - 0.06 * seam;
if (furling) resin -= 0.055;
resin = lerp(resin, 0.73, saturate(guard + webbing + stitch + 0.35 * batten));
Rough = lerp(lerp(resin, 0.75, 0.5 * fold), 0.28, mark);
Rough = min(Rough + 0.08 * crinkle, 0.9);                          // the resin broken along a crinkle line: duller there
Rough = Age >= 0.0 ? lerp(saturate(Rough + 0.17 * sTime + 0.06 * sDirt - 0.12 * (1.0 - sTime)), 0.3, sTape) : Rough;   // texture loop: new resin's sheen, then matt
if (Layout > 3.5 && Layout < 4.5) Rough = lerp(0.3, 0.42, fibre) + 0.1 * fold;     // the film's gloss; the fibres stand proud of it
Rough = lerp(Rough, Detail > 0.5 ? 0.04 : 0.08, win);              // the window's vinyl (its creases are the cloth's, in the normal)
//@LIVE_SAIL_FINISH@
if (scrimFilm)
{
    // A 50 mm repeat with 25 mm diagonals, 12.5 mm lengthwise threads
    // and slight ripples in the film. Clear panels turn hazy with age.
    float trace = 0.0, haze = .5;
    #if !RAYHITGROUPSHADER
    if (Detail > 0.5)
    {
        float2 st = UV0 / .050;
        float fade = 1.0 - smoothstep(150.0,500.0,Depth);
        float3 scrimMask = Texture2DSample(ClothM, ClothMSampler, st).rgb;
        trace = scrimMask.r * fade;
        haze = lerp(.5, scrimMask.g, fade);
        float2 ripple = Texture2DSample(ClothN, ClothNSampler, st).xy * 2.0 - 1.0;
        NormalTS = normalize(NormalTS + float3(.6 * ripple * fade,0));
    }
    #endif
    float sleeve = 1.0 - smoothstep(.075-px,.075+px,UV0.x);
    float tape = saturate(sleeve + batten + .42 * layers + seam);
    col *= 1.0 - .34 * trace - .32 * sleeve - .12 * batten;
    Transmit *= .16 * (1.0 - .6 * trace);
    Rough = lerp(.17 + .13 * haze + .2 * sTime, .54, tape);
}
return col;
""".replace("//@JIB_WINDOW@", JIB_WINDOW).replace("//@SAIL_WEAR_SPLIT@", SAIL_WEAR_SPLIT).replace("//@LIVE_SAIL_FINISH@", LIVE_SAIL_FINISH)


# Commonwealth's separate sail meshes carry the flat pattern in metres (shipkit/frigate/sails.py).
# 24 inch flax duck with a 1.5 inch lap. Square cloths meet at the centre, staysails follow the leech.
SHIP_CANVAS = r"""
float x = lerp(UV0.x, UV2.x, ForeAft);
float y = 1.0 - UV0.y;
float q = x / 0.5715;
float d = (frac(q + 0.5) - 0.5) * 0.5715;
float px = max(0.0005, 0.5 * fwidth(x));
float lap = 1.0 - smoothstep(0.01905-px,0.01905+px,abs(d));
float nearK = saturate(0.01905 / px);
lap *= nearK;
float stitch = (1.0 - smoothstep(0.001-px,0.001+px,abs(abs(d)-0.014))) * saturate(0.001/px);
stitch *= smoothstep(-0.4,0.1,sin(510.0*y)) * saturate(0.007/max(0.0005,fwidth(y)));
float2 edge = min(UV1,1.0-UV1);
float border = 1.0 - smoothstep(0.009,0.014,min(edge.x,edge.y));
float guard = 1.0 - smoothstep(0.045,0.102,edge.x+edge.y);
float heavy = saturate(lap + 0.95*border + 0.7*guard);
float lot = frac(sin(floor(q)*83.72+2.3)*185.37) - 0.5;
float fold = 6.2831853*q + 0.19*sin(3.0*y+q);
float gather = 48.0*x+1.1*sin(y*4.5+q);
float ripple = exp2(-edge.y*22.0)*saturate(0.025/px);
float slope = 0.075*sin(fold)*saturate(0.10/px) + 0.14*sin(gather)*ripple;
slope += 0.19 * sign(d) * (1.0-smoothstep(0.001,0.008,abs(abs(d)-0.01905))) * saturate(0.005/px);
NormalTS = normalize(float3(slope,0.034*sin(3.0*y+q)*nearK,1.0));
Transmit = C.rgb * (0.40 - 0.31*heavy);
return C.rgb * (0.97 + 0.096*lot*saturate(0.10/px) - 0.24*heavy - 0.28*stitch - 0.043*ripple*cos(gather));
"""


def build_ship_canvas():
    mat = new_material("M_ShipCanvas")
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
    f3 = unreal.CustomMaterialOutputType.CMOT_FLOAT3
    c = custom(mat, SHIP_CANVAS, ["C", "UV0", "UV1", "UV2", "ForeAft"], f3, -500, 100,
               extra_outputs=[("Transmit", f3), ("NormalTS", f3)])
    connect(vector(mat, "Color", (0.72, 0.66, 0.52, 1), -1050, -100), "", c, "C")
    connect(scalar(mat, "ForeAft", 0.0, -1050, 70), "", c, "ForeAft")
    for i in range(3):
        connect(node(mat, unreal.MaterialExpressionTextureCoordinate, -1050, 210+130*i, coordinate_index=i), "", c, f"UV{i}")
    MEL.connect_material_property(c, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(c, "Transmit", unreal.MaterialProperty.MP_SUBSURFACE_COLOR)
    MEL.connect_material_property(c, "NormalTS", unreal.MaterialProperty.MP_NORMAL)
    MEL.connect_material_property(scalar(mat, "Roughness", 0.90, -450, 460), "", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    # Update imported instances in place. On a clean build import_frigate creates them later.
    for name, roughness in (("Sailcloth", 0.90), ("SailclothFA", 0.90), ("Hemp", 0.79), ("Tarred", 0.55)):
        path = "/Game/Boats/Frigate/Materials/MI_Frigate_" + name
        if not unreal.EditorAssetLibrary.does_asset_exist(path):
            continue
        mi = unreal.load_asset(path)
        if name.startswith("Sailcloth"):
            MEL.set_material_instance_parent(mi, mat)
            MEL.set_material_instance_scalar_parameter_value(mi, "ForeAft", float(name == "SailclothFA"))
        MEL.set_material_instance_scalar_parameter_value(mi, "Roughness", roughness)
        MEL.update_material_instance(mi)
        unreal.EditorAssetLibrary.save_loaded_asset(mi)


def sail_marks_texture():
    import os
    path = f"{FOLDER}/T_SailMarks"
    src = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "Artifacts", "textures", "T_SailMarks.png")
    if not os.path.isfile(src) and unreal.EditorAssetLibrary.does_asset_exist(path):
        return unreal.load_asset(path)
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", src)
    task.set_editor_property("destination_path", FOLDER)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", True)
    ASSETS.import_asset_tasks([task])
    return unreal.load_asset(path)


def connect_sail_fabric(mat, c):
    connect(scalar(mat, "Pennant", 0.0, -1400, 1450), "", c, "Pennant")
    connect(scalar(mat, "Cut", 0.0, -1400, 1550), "", c, "Cut")
    for i, (pin, suffix, kind) in enumerate((
            ("SailWeave", "M", unreal.MaterialSamplerType.SAMPLERTYPE_MASKS),
            ("SailNormal", "N", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL))):
        path = "/Game/Boats/Detail/T_Detail_Sailcloth_" + suffix
        if not unreal.EditorAssetLibrary.does_asset_exist(path):
            # As for the packed boat materials, bootstrap precedes the detail import.
            if suffix == "N":
                path = "/Engine/EngineMaterials/DefaultNormal"
            else:
                path = "/Engine/EngineResources/WhiteSquareTexture"
                kind = unreal.MaterialSamplerType.SAMPLERTYPE_COLOR
        source = node(mat, unreal.MaterialExpressionTextureObject, -2000, 1800+150*i,
                      texture=unreal.load_asset(path), sampler_type=kind)
        connect(source, "", c, pin)


def build_sail_cloth():
    """M_SailCloth: two-sided Dacron that lets the sun through (two-sided foliage: lit from behind it glows), with the
    seams, batten pockets, insignia and number drawn from the cloth mesh's UVs (FSailCloth)."""
    mat = new_material("M_SailCloth")
    mat.set_editor_property("two_sided", True)
    # Masked for the jib's window (see-through, dithered); every other pixel is opaque cloth.
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    mat.set_editor_property("opacity_mask_clip_value", 0.5)   # (DitherTemporalAA: a pixel is drawn with the alpha's chance at 0.5)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
    color = vector(mat, "Color", (0.70, 0.68, 0.63, 1), -1200, -100)
    battens = scalar(mat, "Battens", 0.0, -1200, 50)
    marks = scalar(mat, "Marks", 0.0, -1200, 150)
    sailnum = scalar(mat, "SailNum", 1288.0, -1400, 350)
    saildig = scalar(mat, "SailDigits", 4.0, -1400, 450)
    height = scalar(mat, "Height", 7.6, -1200, 250)
    layout = scalar(mat, "Layout", 0.0, -1400, 50)
    bcount = scalar(mat, "BattenCount", 4.0, -1400, 150)
    full = scalar(mat, "FullBattens", 0.0, -1400, 250)
    fade = scalar(mat, "Fade", 0.0, -1400, 700)
    # Sails look: the leech's lean (the pawn, from the sail's strips), the class's cloth width, a jib's window.
    lean = scalar(mat, "LeechLean", 0.25, -1600, 700)
    panelw = scalar(mat, "PanelWidth", 0.9, -1600, 800)
    window = scalar(mat, "Window", 0.0, -1600, 900)
    # Boat fidelity 4: the sailmaker's detail (the pawn sets Detail 1 on High and Ultra), the boat's age and care, the
    # camera distance the seams and stitches size themselves by.
    detail = scalar(mat, "Detail", 0.0, -1400, 800)
    age = scalar(mat, "Age", -1.0, -1400, 900)
    care = scalar(mat, "Care", 0.5, -1400, 1000)
    depth = node(mat, unreal.MaterialExpressionPixelDepth, -1400, 1100)
    rough = scalar(mat, "Roughness", 0.62, -400, 300)
    tex = node(mat, unreal.MaterialExpressionTextureObjectParameter, -1200, 350, parameter_name="SailMarks", texture=sail_marks_texture())
    # The pawn binds class-specific maps here for cotton (1) or film over scrim (2).
    cloth = scalar(mat, "Cloth", 0.0, -1600, 1500)
    weave_path = "/Game/Boats/Detail/T_Detail_Sailcloth_N"
    weave = weave_path if unreal.EditorAssetLibrary.does_asset_exist(weave_path) else "/Engine/EngineMaterials/DefaultNormal"
    cloth_n = node(mat, unreal.MaterialExpressionTextureObjectParameter, -1800, 1500, parameter_name="ClothN",
                   texture=unreal.load_asset(weave), sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    cloth_m = node(mat, unreal.MaterialExpressionTextureObjectParameter, -1800, 1650, parameter_name="ClothM",
                   texture=masks_default(), sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    uv = [node(mat, unreal.MaterialExpressionTextureCoordinate, -1200, 500 + 100 * i, coordinate_index=i) for i in range(3)]
    # The face (+1 starboard): the cloth grid's winding (FSailCloth::Triangles) puts its front face to starboard on every class.
    face = node(mat, unreal.MaterialExpressionTwoSidedSign, -1400, 600)
    # Realism audit 3: the cloth's translucency, the vertex normal and view direction (the draft's shading), the sun.
    transl = scalar(mat, "Translucency", 0.34, -1600, 1000)
    vn = node(mat, unreal.MaterialExpressionVertexNormalWS, -1600, 1100)
    camv = node(mat, unreal.MaterialExpressionCameraVectorWS, -1600, 1200)
    sundir = node(mat, unreal.MaterialExpressionSkyAtmosphereLightDirection, -1600, 1300)
    c = custom(mat, SAIL_CODE, ["C", "Battens", "Marks", "Height", "Tex", "UV0", "UV1", "UV2", "Layout", "BattenCount", "FullBattens", "SailNum", "SailDigits", "Face", "R", "Fade", "Detail", "Age", "Care", "Depth", "LeechLean", "PanelWidth", "Window",
                                  "Translucency", "VN", "CamV", "SunDir", "WP", "Cloth", "ClothN", "ClothM", "SailWeave", "SailNormal", "Pennant", "Cut"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -700, 100,
               extra_outputs=[("Transmit", unreal.CustomMaterialOutputType.CMOT_FLOAT3), ("NormalTS", unreal.CustomMaterialOutputType.CMOT_FLOAT3),
                              ("Rough", unreal.CustomMaterialOutputType.CMOT_FLOAT1), ("Metal", unreal.CustomMaterialOutputType.CMOT_FLOAT1)])
    for src, pin in ((color, "C"), (battens, "Battens"), (marks, "Marks"), (height, "Height"), (tex, "Tex"), (uv[0], "UV0"), (uv[1], "UV1"), (uv[2], "UV2"),
                     (layout, "Layout"), (bcount, "BattenCount"), (full, "FullBattens"), (sailnum, "SailNum"), (saildig, "SailDigits"), (face, "Face"), (fade, "Fade"),
                     (detail, "Detail"), (age, "Age"), (care, "Care"), (depth, "Depth"), (lean, "LeechLean"), (panelw, "PanelWidth"), (window, "Window"),
                     (transl, "Translucency"), (vn, "VN"), (camv, "CamV"), (sundir, "SunDir"),
                     (node(mat, unreal.MaterialExpressionWorldPosition, -1600, 1400), "WP"), (cloth, "Cloth"), (cloth_n, "ClothN"), (cloth_m, "ClothM")):
        connect(src, "RGBA" if src is color else "", c, pin)
    connect_sail_fabric(mat, c)
    MEL.connect_material_property(c, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(c, "Transmit", unreal.MaterialProperty.MP_SUBSURFACE_COLOR)
    connect(rough, "", c, "R")
    MEL.connect_material_property(c, "Rough", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.connect_material_property(c, "NormalTS", unreal.MaterialProperty.MP_NORMAL)
    MEL.connect_material_property(c, "Metal", unreal.MaterialProperty.MP_METALLIC)
    wmask = custom(mat, JIB_WINDOW_MASK, ["UV0", "UV2", "Window", "VN", "CamV", "Detail", "Cloth", "Height", "LeechLean", "Age"], unreal.CustomMaterialOutputType.CMOT_FLOAT1, -700, 600)
    for src, pin in ((uv[0], "UV0"), (uv[2], "UV2"), (window, "Window"), (vn, "VN"), (camv, "CamV"), (detail, "Detail"),
                     (cloth, "Cloth"), (height, "Height"), (lean, "LeechLean"), (age, "Age")):
        connect(src, "", wmask, pin)
    dither = node(mat, unreal.MaterialExpressionMaterialFunctionCall, -400, 600)
    dither.set_editor_property("material_function", unreal.load_asset("/Engine/Functions/Engine_MaterialFunctions02/Utility/DitherTemporalAA"))
    connect(wmask, "", dither, "Alpha Threshold")
    MEL.connect_material_property(dither, "", unreal.MaterialProperty.MP_OPACITY_MASK)
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    # Instances: the J/22 main (battens, insignia, number), the jib, the spinnaker (nylon, red).
    # Graphics G6: off-white Dacron (0.82 read as paper white in the blind test), a resin sheen (roughness 0.5).
    for name, col, bat, mk, h in (("MI_Sail_Main", (0.70, 0.68, 0.63), 1.0, 1.0, 7.6), ("MI_Sail_Jib", (0.71, 0.69, 0.64), 0.0, 0.0, 7.5),
                                  ("MI_Sail_Spinnaker", (0.55, 0.03, 0.03), 0.0, 0.0, 7.0)):
        path = f"{FOLDER}/{name}"
        mi = unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else \
            ASSETS.create_asset(name, FOLDER, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        MEL.set_material_instance_parent(mi, mat)
        MEL.set_material_instance_vector_parameter_value(mi, "Color", unreal.LinearColor(col[0], col[1], col[2], 1.0))
        # (realism audit 3: nylon lets more light through than resinated Dacron)
        for pname, value in (("Battens", bat), ("Marks", mk), ("Height", h), ("Roughness", 0.5 if name != "MI_Sail_Spinnaker" else 0.45),
                             ("Translucency", 0.34 if name != "MI_Sail_Spinnaker" else 0.45)):
            MEL.set_material_instance_scalar_parameter_value(mi, pname, value)
        MEL.update_material_instance(mi)
        unreal.EditorAssetLibrary.save_loaded_asset(mi)


def build_telltale():
    """M_Telltale: two-sided ribbons coloured by vertex colour (red to port, green to starboard)."""
    mat = new_material("M_Telltale")
    mat.set_editor_property("two_sided", True)
    vc = node(mat, unreal.MaterialExpressionVertexColor, -500, 0)
    rough = node(mat, unreal.MaterialExpressionConstant, -500, 200, r=0.7)
    MEL.connect_material_property(vc, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)


# ---------------------------------------------------------------- water, Visual V4 (Medium and High)
NUM_LONG = 24  # FWaveField's first eight bands (under AWaterSurface::SplitHz, 3.6 m and longer)


def long_wave_terms():
    """The physics' wave trains longer than 3.6 m (its first eight bands), drawn exactly, with Gerstner choppiness:
    vertices move toward the crests (crests sharpen, troughs flatten); the Jacobian of that map is where crests fold.
    Straight-line code (no branches): the vertex shader runs it for every ring vertex."""
    lines = []
    for i in range(NUM_LONG):
        amp = f"A{i // 4}s.{'xyzw'[i % 4]}"
        w = f"W{i}"
        arg = f"{w}.x * p.x + {w}.y * p.y - {w}.z * T + {w}.w"
        lines.append(f"{{ float s, c; sincos({arg}, s, c); float k = length({w}.xy); float2 kd = {w}.xy / k; h += {amp} * s; d += Chop * {amp} * kd * c; "
                     f"float a = {amp} * saturate(6.2832 / (k * spacing) / 4.0 - 1.0); lsx += a * {w}.x * c; lsy += a * {w}.y * c; "
                     f"float q = Chop * a * s / k; ljxx -= q * {w}.x * {w}.x; ljyy -= q * {w}.y * {w}.y; ljxy -= q * {w}.x * {w}.y; }}")
    return "\n".join(lines)


FAR_WAKE_RES = 1024  # FFarWakeMap::Res


def far_wake_hlsl():
    """docs/far-wake/ (vessel water V2): every vessel's lane at any distance, from AWaterSurface's far wake map
    (FFarWakeMap: wrap-around, FAR_WAKE_RES cells of FarWakeRect.z / FAR_WAKE_RES m round FarWakeRect.xy, w 1 = on; point
    sampled). Each cell: when she passed (s, render clock), how far across her track (m, signed), her beam (m, 0 empty),
    floor = white x 255 + fraction = smoothing. The cell under the pixel says whether any lane is here (one tap for most
    of the sea); then its four nearest centres, weighted among the ones that hold a track. The look mirrors
    FFarWakeMap::Look (keep in step): laneSlick (the wind's ripples smoothed: a paler lane) and laneWhite (the white core
    for her first length, then thin lines along the edges). fwAa (the pixel's footprint) is taken outside the branch."""
    n = FAR_WAKE_RES
    tap = lambda i, j: (f"float4 fw{i}{j} = FarWakeMap.SampleLevel(FarWakeMapSampler, (float2(fwB.y + {j}.0, fwB.x + {i}.0) + 0.5) / {n}.0, 0); "
                        f"float fwW{i}{j} = {'fwF.x' if i else '(1.0 - fwF.x)'} * {'fwF.y' if j else '(1.0 - fwF.y)'} * step(1e-6, fw{i}{j}.z);")
    return f"""// docs/far-wake/: lanes astern at any distance (FFarWakeMap; FFarWakeMap::Look mirrors this).
float laneSlick = 0.0, laneWhite = 0.0;
float fwAa = 0.5 * length(fwidth(p.xy));
[branch] if (FarWakeRect.w > 0.0 && all(abs(p.xy - FarWakeRect.xy) < 0.5 * FarWakeRect.z - 8.0))
{{
    float fwCell = FarWakeRect.z / {n}.0;
    float2 fwN = floor(p.xy / fwCell);
    float4 fwC = FarWakeMap.SampleLevel(FarWakeMapSampler, (float2(fwN.y, fwN.x) + 0.5) / {n}.0, 0);
    [branch] if (fwC.z > 0.0)
    {{
        float2 fwQ = p.xy / fwCell - 0.5;
        float2 fwB = floor(fwQ);
        float2 fwF = fwQ - fwB;
        {tap(0, 0)}
        {tap(0, 1)}
        {tap(1, 0)}
        {tap(1, 1)}
        float fwW = fwW00 + fwW01 + fwW10 + fwW11;
        float4 fwS = (fwW00 * fw00 + fwW01 * fw01 + fwW10 * fw10 + fwW11 * fw11) / max(fwW, 1e-6);
        float fwAge = max(T - fwS.x, 0.0);
        float fwBk = saturate((fwS.z - 2.0) / 25.0);
        float fwLife = lerp(45.0, 300.0, fwBk);
        float fwTw = lerp(6.0, 45.0, fwBk);
        float fwWhite = floor(fwS.w) / 255.0;
        float fwSlk = fwS.w - floor(fwS.w);
        float fwD = abs(fwS.y);
        float fwHw = 0.5 * fwS.z * (1.0 + 0.5 * sqrt(saturate(fwAge / (0.3 * fwLife))));
        float fwSoft = max(0.25 * fwHw, fwAa);
        float fwIn = 1.0 - smoothstep(fwHw - fwSoft, fwHw + fwSoft, fwD);
        float fwFade = 1.0 - smoothstep(0.3 * fwLife, fwLife, fwAge);
        laneSlick = fwSlk * fwIn * fwFade * step(0.1, fwS.z);
        float fwCore = fwWhite * fwIn * (1.0 - smoothstep(0.3 * fwTw, fwTw, fwAge));
        float fwEw = max(0.08 * fwHw + 0.3, fwAa);
        float fwE = (fwD - fwHw) / fwEw;
        laneWhite = max(fwCore, 0.6 * fwWhite * exp(-fwE * fwE) * (1.0 - smoothstep(0.15 * fwLife, 0.5 * fwLife, fwAge))) * step(0.1, fwS.z);
    }}
}}
"""


NUM_SHIP_WAKES = 4  # FKelvinWake::MaxSources


def ship_wake_terms():
    """docs/ship-wake/ (vessel water Build 3): the passing power vessels' Kelvin wakes, the same closed form the boats
    float on (FKelvinWake::Add in KelvinWake.cpp: keep them in step). ShipWakeA<i> is her position now (map m, AWaterSurface
    carries it on to WaveTime) and heading (cos, sin); ShipWakeB<i> her speed (m/s), length (m) and amplitude (m; 0 = no
    source). Only the drawn copy fades waves shorter than four vertex spacings (the mesh can't carry them). Adds to the
    height h and the long slopes lsx, lsy (the pixels' normals)."""
    def wave(t, w):
        return (f"{{ float c = rsqrt(1.0 + {t} * {t}); float s = {t} * c; float k = 9.80665 / max(kV * kV * c * c, 1e-4); "
                f"float lam = 6.2831853 / k; float mn = max(0.03 * kL, 0.4); float r = lam / (1.5 * kL); "
                f"float a = {w} * smoothstep(mn, 2.0 * mn, lam) / (1.0 + r * r * r * r) * smoothstep(2.0 * spacing, 4.0 * spacing, lam); "
                f"float sp, cp; sincos(k * (kxa * c + abs(kya) * s), sp, cp); "
                f"kH += a * cp; kGx -= a * sp * k * c; kGy -= a * sp * k * s * kSy; }}")
    a_list = ", ".join(f"ShipWakeA{i}" for i in range(NUM_SHIP_WAKES))
    b_list = ", ".join(f"ShipWakeB{i}" for i in range(NUM_SHIP_WAKES))
    # One loop body (not four copies): the vertex shader stays small (registers, occupancy) and the whole thing is skipped
    # when there are no sources (AWaterSurface packs them first-to-last, so ShipWakeB0.z 0 means none).
    return f"""// docs/ship-wake/: passing power vessels' Kelvin wakes (FKelvinWake), after the long waves' distance fade.
[branch] if (ShipWakeB0.z > 0.0)
{{
    float4 swA[{NUM_SHIP_WAKES}] = {{ {a_list} }};
    float4 swB[{NUM_SHIP_WAKES}] = {{ {b_list} }};
    [loop] for (int swI = 0; swI < {NUM_SHIP_WAKES}; swI++)
    {{
        float4 swa = swA[swI], swb = swB[swI];
        [branch] if (swb.z <= 0.0) break;
        float kV = swb.x, kL = max(swb.y, 1.0);
        float kdx = p.x - swa.x, kdy = p.y - swa.y;
        float kxa = kdx * swa.z + kdy * swa.w;      // along her heading (negative astern)
        float kya = -kdx * swa.w + kdy * swa.z;     // to starboard
        float kR = sqrt(kxa * kxa + kya * kya);
        [branch] if (kxa < 0.0 && kR < 1500.0 && kV >= 0.3)
        {{
            float kFade = smoothstep(0.25 * kL, kL, kR) * (1.0 - smoothstep(1000.0, 1500.0, kR));
            float kTh = atan2(abs(kya), -kxa);
            float kOv = max(kTh - 0.339836909, 0.0) / 0.0174532925;
            float kBase = swb.z * kFade * exp(-kOv * kOv);
            float kTan = min(tan(min(kTh, 0.339836909)), 0.9999 * 0.353553391);
            float kRr = max(kR, kL);
            float kDisc = sqrt(max(1.0 - 8.0 * kTan * kTan, 0.0));
            float kTt = (1.0 - kDisc) / (4.0 * max(kTan, 1e-6));
            float kTd = (1.0 + kDisc) / (4.0 * max(kTan, 1e-6));
            float kWt = 0.35 * (1.0 - smoothstep(0.7, 1.0, min(kTh / 0.339836909, 1.0))) * sqrt(kL / kRr);
            float kWd = kTan < 1e-6 ? 0.0 : pow(kL / kRr, 1.0 / 3.0);
            float kSy = kya < 0.0 ? -1.0 : 1.0;
            float kH = 0.0, kGx = 0.0, kGy = 0.0;
            {wave("kTt", "kWt")}
            {wave("kTd", "kWd")}
            h += kBase * kH;
            lsx += kBase * (kGx * swa.z - kGy * swa.w);
            lsy += kBase * (kGx * swa.w + kGy * swa.z);
        }}
    }}
}}
"""



def far_wake_block():
    """The far wake lanes in V4_SHADE, then their hand-over to the wake grid (its own water is the lane: her near field)."""
    return far_wake_hlsl() + """// Inside the wake grid its own water is the lane (her near field): the far lane hands over across its outer tenth.
{
    float fwGrid = wkInN ? saturate(min(min(wg.x, 1.0 - wg.x), min(wg.y, 1.0 - wg.y)) / 0.1) : 0.0;
    laneSlick *= 1.0 - fwGrid; laneWhite *= 1.0 - fwGrid;
    wakeSlick = max(wakeSlick, laneSlick);
}"""


# M_WaterV4's permutations (docs/ship-wake/, docs/far-wake/): code a runtime branch skips still costs the shader its
# registers, so the ship wakes (vertex) and the far wake lanes (pixel) are compiled only where they are used. Instances
# of M_WaterV4 by static switches; AWaterSurface::WaterV4Parent picks one (keep the names in step).
WATER_V4_VARIANTS = {"MI_WaterV4_Ships": (True, False), "MI_WaterV4_FarWake": (False, True), "MI_WaterV4_ShipsFarWake": (True, True)}

# Keep displacement and shading on exactly the same feather. WakeBlend 3 is
# the large hull grid. The existing small craft keep their linear metre.
FINE_WAKE_WEIGHT = """
    float insideM = fe - 8.0 * WakeGridRectPrev.z / WakeGridRectPrev.w - 0.25;
    float fw = WakeBlend > 2.5 ? smoothstep(0.0, 3.0, insideM) : saturate(insideM);
"""

V4_WPO = """
// The vertex: the long waves (their height and choppy displacement; and their slopes and fold, which the pixels get
// interpolated: at 3.6 m and longer the mesh carries them, each train fading before the mesh spacing would alias it).
float3 p = P * 0.01;
float3 cam = Cam * 0.01;
float dist = distance(p.xy, cam.xy);
float fade = saturate(1.0 - dist / Fade);
float spacing = max(0.5, dist / 64.0);
float h = 0.0;
float2 d = float2(0.0, 0.0);
float lsx = 0.0, lsy = 0.0, ljxx = 1.0, ljyy = 1.0, ljxy = 0.0;
""" + SEA_ATLAS + sea_amps(NUM_LONG) + long_wave_terms() + """
h *= fade; d *= fade;
lsx *= fade; lsy *= fade;
LongH = h;   // docs/blow-sea/: the long waves' own height (no chop, wake or ocean), for the storm water look's crests
ljxx = lerp(1.0, ljxx, fade); ljyy = lerp(1.0, ljyy, fade); ljxy *= fade;
SHIP_WAKE_TERMS
// The short waves (FFT of the same spectrum, FWaveDetail), near the camera.
float df = saturate(1.0 - dist / DetailP.z);
[branch] if (df > 0.0)
{
    float4 da = DetailA.SampleLevel(DetailASampler, float2(p.y, p.x) / DetailP.x + 0.5 / 128.0, 0);
    h += da.r * df * SShort;
    d += da.gb * df * SShort;
    // docs/chop-cascades/: the long chop (1.6-4 m) on its own 61.7 m tile with its axes turned (DetailQ: tile, cos, sin,
    // on), so its repeat never lines up with the chop's 23 m one; its displacement turned back into the map frame.
    [branch] if (DetailQ.w > 0.0)
    {
        float2 lq = float2(DetailQ.y * p.x + DetailQ.z * p.y, -DetailQ.z * p.x + DetailQ.y * p.y);
        float4 dd = DetailD.SampleLevel(DetailDSampler, float2(lq.y, lq.x) / DetailQ.x + 0.5 / 128.0, 0);
        h += dd.r * df * SShort;
        d += float2(DetailQ.y * dd.g - DetailQ.z * dd.b, DetailQ.z * dd.g + DetailQ.y * dd.b) * df * SShort;
    }
}
// The water the boats push around (FWakeGrid). docs/wake-blend/: two of its 30 Hz steps blended on the render clock
// (WakeBlend toward the newer, WakeGrid), each through its own rect (the grid re-centres in whole cells between steps).
float2 wg = (p.xy - WakeGridRect.xy) / WakeGridRect.z;
float wkN = 0.0, wkP = 0.0;
[branch] if (all(wg > 0.0) && all(wg < 1.0)) wkN = WakeGrid.SampleLevel(WakeGridSampler, float2(wg.y, wg.x), 0).r;
[branch] if (WakeBlend < 0.999)
{
    float2 wgp = (p.xy - WakeGridRectPrev.xy) / WakeGridRectPrev.z;
    [branch] if (all(wgp > 0.0) && all(wgp < 1.0)) wkP = WakeGridPrev.SampleLevel(WakeGridPrevSampler, float2(wgp.y, wgp.x), 0).r;
}
// docs/gpu-water/ part 3 (hull flow): WakeBlend 2 is the fine mode (the GPU wake never blends two steps, so WakeGridPrev is
// free): WakeGridPrev holds the fine hull grid, a few centimetres a cell round the player's boat, drawn instead of the main
// grid inside its rect from a metre inside its sponge (keep in step with HullFlow::FineWeight).
[branch] if (WakeBlend > 1.5)
{
    float2 fg = (p.xy - WakeGridRectPrev.xy) / WakeGridRectPrev.z;
    float fe = min(min(fg.x, 1.0 - fg.x), min(fg.y, 1.0 - fg.y)) * WakeGridRectPrev.z;
""" + FINE_WAKE_WEIGHT + """
    [branch] if (fw > 0.0) wkN = lerp(wkN, WakeGridPrev.SampleLevel(WakeGridPrevSampler, float2(fg.y, fg.x), 0).r, fw);
}
h += WakeBlend < 0.999 ? lerp(wkP, wkN, WakeBlend) : wkN;
float ho = 0.0, osx = 0.0, osy = 0.0;
float om = 0.0;
[branch] if (OceanP.z > 0.0)
{
    float2 mr = (p.xy - OceanMaskRect.xy) / OceanMaskRect.zw;
    om = (all(mr >= 0.0) && all(mr <= 1.0)) ? OceanMask.SampleLevel(OceanMaskSampler, float2(mr.y, mr.x), 0).r : 1.0;
}
// W2 (the gulf-swell handoff): the FFT ocean only where the mask lets the open sea in.
[branch] if (om > 0.001)
{
    float of = om * saturate(1.0 - dist / OceanP.w);
    float4 oa = OceanP.z > 1.5 ? 0.0 : OceanA.SampleLevel(OceanASampler, float2(p.y, p.x) / OceanP.x + 0.5 / 64.0, 0);
    float4 ob = OceanB.SampleLevel(OceanBSampler, float2(p.y, p.x) / OceanP.y + 0.5 / 64.0, 0);
""" + BIG_SEAS_HLSL + """
    ho = (oa.r + ob.r + bh) * of;
    // docs/big-seas/: the ladder's slopes go to the pixels with the long waves' (its shortest waves are 30 m, eight
    // vertices or more each out to 4 m rings), so the pixel shader reads only cascade 0 (OceanB) as before.
    osx = bsx * of; osy = bsy * of;
}
// The long waves' slopes and fold for the pixels (interpolated), from the same sincos.
LongN = float4(lsx + osx, lsy + osy, ljxx * ljyy - ljxy * ljxy, 0.0);
// The shore: waves grow a little as they feel the bottom (shoaling) and die on the beach.
float2 su = (p.xy - ShoreRect.xy) / ShoreRect.z;
float swRise = 0.0;
[branch] if (ShoreRect.w > 0.0 && all(su > 0.0) && all(su < 1.0))
{
    float4 surfMap = ShoreMap.SampleLevel(ShoreMapSampler, float2(su.y, su.x), 0);
    float sd = surfMap.r;
    // Broad shallow banks span the shore window. Ease the local displacement out at the boundary.
    float2 bankEdge = min(su, 1.0 - su);
    float bankFade = ShoreRect.w > 1.5 ? smoothstep(0.0, 0.18, min(bankEdge.x, bankEdge.y)) : 1.0;
    float k = lerp(1.0, saturate(sd / 0.6) * (1.0 + 0.25 * saturate(1.0 - sd / 2.0)), bankFade);
    h *= k; d *= k; ho *= k;
    LongH *= k;
""" + shore_wash.WATER_VERTEX + shore_wash.BEACH_VERTEX + """    swRise *= bankFade;
}
// Inside the player's hulls: the drawn sea must not show in her cockpit, cabin or hulls. Where the water surface is
// inside a hull, above its bottom (FHullClipMap: every hull's FHullShape::BottomZ, sheer and deck edge on one grid in
// the boat frame, A origin and B/C/D her axes in the world, HullClipRect its corner and size), it drops just below that
// bottom, so it hides under the hull's own skin and never shows outside it: under the overhangs, where the bottom is
// above the water, and between a multihull's hulls nothing changes (V7 dropped 2 m over 80% of the deck plan, which
// opened a pit beside the bow and the stern seen from a low camera). The drop is continuous, zero where the water meets
// the skin, faded over the last 5 cm inside the deck edge and the ends. Water over the sheer (a knockdown) still drops,
// faded over the last 15 cm inside the gunwale. Keep it in step with FHullClipMap::Drop. HullClipH.z = 1: the V7 clip
// (-SailingClassicHullClip).
// Only the vertices within her length of the hull's origin do the work (the water vertex shader runs for every ring
// vertex: done everywhere it cost 0.3 ms on High).
float hin = 0.0;
float2 hr0 = p.xy - HullClipA.xy;
[branch] if (HullClipH.z < 1.5 && HullClipA.w > 0.0 && dot(hr0, hr0) < HullClipRect.z * HullClipRect.z + HullClipRect.w * HullClipRect.w)
{
    float3 hq = float3(p.xy + d, h + ho) - HullClipA.xyz;
    float hbx = dot(hq, HullClipB.xyz);
    float hby = dot(hq, HullClipC.xyz);
    float hbz = dot(hq, HullClipD.xyz);
    float4 hc = HullClipMap.SampleLevel(HullClipMapSampler, (float2(hbx, hby) - HullClipRect.xy) / HullClipRect.zw, 0);
    float himm = hbz - hc.r;
    float hedge = saturate(min(hc.b, hc.a) / (hbz < hc.g ? 0.05 : 0.15));
    hin = min(max(HullClipH.w, 2.0), max(0.0, 1.1 * himm + 0.03 * saturate(himm / 0.05)) / max(HullClipD.z, 0.3)) * hedge;
    // V7: 80% of the deck plan, flat, 2 m down.
    float2 hh = normalize(HullClipB.xy + float2(1e-6, 0.0));
    float2 hr = p.xy - HullClipA.xy;
    float obx = dot(hr, hh);
    float oby = -hr.x * hh.y + hr.y * hh.x - HullClipF.z;
    float ofu = (obx - HullClipE.z) / max(HullClipE.x - HullClipE.z, 0.1);
    float oau = (HullClipE.z - obx) / max(HullClipF.x, 0.1);
    float ohb = obx > HullClipE.z ? HullClipE.w * sqrt(saturate(1.0 - ofu * ofu)) : HullClipE.w - HullClipF.y * oau * oau;
    float oin = 2.0 * saturate((0.8 * ohb - abs(oby)) / 0.1) * step(HullClipE.y + 0.2, obx) * step(obx, HullClipE.x - 0.3);
    hin = lerp(hin, oin, HullClipH.z);
}
// The water's height for the pixels (the boats' white water: V4_SHADE's hullFoam).
LongN.w = h + ho + swRise;
// docs/gpu-water/ part 3: under the hull patch (HullPatch: corner x, y, side m, w 1 when shown) the camera's rings drop out
// of its way, by their own spacing (PatchCPD, the primitive's custom data 0: a ring's spacing, -1 the patch itself, 0
// anything else): none within a ring cell of the patch's edge, 3 m a cell further in, none for a ring as coarse as a
// quarter of the patch. Keep in step with HullFlow::RingDrop.
float ringDrop = 0.0;
[branch] if (HullPatch.w > 0.0 && PatchCPD > 0.0 && 4.0 * PatchCPD <= HullPatch.z)
{
    float2 pq = p.xy - HullPatch.xy;
    float pe = min(min(pq.x, HullPatch.z - pq.x), min(pq.y, HullPatch.z - pq.y));
    ringDrop = 3.0 * saturate((pe - PatchCPD) / PatchCPD);
}
return float3(d.x * 100.0, d.y * 100.0, (h + ho + swRise - hin - ringDrop) * 100.0);
"""

# T_FoamLace's channel means (Tools/water/make_foam_texture.py prints them; each matches the sine pattern it replaced).
FOAM_MEAN = "float3(0.2498, 0.1249, 0.2500)"

# Water touches (docs/water-touches/): the animals' rings (FWaterLife::Rings through Sailing::FTouchRingTable). TouchRings is
# one RGBA float texture: 64 x 64 cells of 4 m round the camera, each listing up to four rings (index + 1), then the ring table
# two texels a ring (north and east from the corner, radius, crest width; strength). TouchP: the grid's corner (map m) and z = 1
# when on (0: -SailingClassicWaterTouches, or no rings). Each ring is a short train of ripples (TouchRingProfileSlope: keep
# them in step; SailingSim.Visual.TouchRings), added to the slopes like the rain's; faded where its crest is under two pixels.
TOUCH_RINGS = """
float tFoot = max(length(ddx(p.xy)), length(ddy(p.xy)));
[branch] if (TouchP.z > 0.5)
{
    float2 tl = (p.xy - TouchP.xy) / 4.0;
    [branch] if (all(tl >= 0.0) && all(tl < 64.0))
    {
        float2 tc = floor(tl);
        float4 ids = TouchRings.SampleLevel(TouchRingsSampler, (float2(tc.y, tc.x) + 0.5) / float2(64.0, 70.0), 0);
        for (int k = 0; k < 4; k++)
        {
            float id = k == 0 ? ids.x : (k == 1 ? ids.y : (k == 2 ? ids.z : ids.w));
            if (id < 0.5) break;
            float ti = round(id) - 1.0;
            float tx = 2.0 * fmod(ti, 32.0), ty = 64.0 + floor(ti / 32.0);
            float4 ra = TouchRings.SampleLevel(TouchRingsSampler, (float2(tx, ty) + 0.5) / float2(64.0, 70.0), 0);
            float rs = TouchRings.SampleLevel(TouchRingsSampler, (float2(tx + 1.0, ty) + 0.5) / float2(64.0, 70.0), 0).x;
            float2 toff = p.xy - TouchP.xy - ra.xy;
            float tr = length(toff);
            float tw = max(ra.w, 0.005);
            float tx2 = (tr - ra.z) / tw;
            if (abs(tx2) > 3.5) continue;
            float tu = (tx2 + 0.8) / 1.4;
            float tslope = exp(-tu * tu) * (-3.14159265 * sin(3.14159265 * tx2) - (2.0 * tu / 1.4) * cos(3.14159265 * tx2));
            float2 tg = toff / max(tr, 1e-3) * (rs * 0.08 * tslope * saturate(tw / (2.0 * tFoot + 1e-4) - 0.5));
            sx += tg.x; sy += tg.y;
        }
    }
}
"""

# ---------------------------------------------------------------- foam memory (docs/foam-memory/; storm O2, O4)
# The foam the breakers leave, remembered 20-40 s over 256-512 m round the camera (Sailing::FFoamMemory, AWaterSurface::
# UpdateFoamMemory): FoamMemory R the share of each 1 m cell under old foam, G how freshly the water broke, B reserved for
# the far wake map (vessel water V2), A spare; FoamMemoryRect x0, y0, size (m), w 1 when on (-SailingNoFoamMemory: 0).
# FoamMemoryP x 1 = the bubble glow (-SailingNoBubbleGlow: 0), y 1 = O2's streak cover on the gale rows
# (-SailingClassicGaleStreaks: 0). Read with FoamGrid's sampler (both clamp, bilinear): no new sampler slot.
# O2's streak cover by the air's mean wind (knots): FFoamMemory::StreakCover (keep them in step;
# SailingSim.Visual.StreakCover holds the C++).
STREAK_COVER = "(smoothstep(26.0, 32.0, k_) / (1.0 + exp(-((k_) - 52.0) / 8.0)))"
FOAM_MEMORY_READ = """// ---- Foam memory: read (docs/foam-memory/) ----
float memF = 0.0, memFresh = 0.0, memIn = 0.0;
float2 mgr = (p.xy - FoamMemoryRect.xy) / max(FoamMemoryRect.z, 1.0);
[branch] if (FoamMemoryRect.w > 0.0 && all(mgr > 0.0) && all(mgr < 1.0))
{
    // Cross-faded to the gale rows (below) over the layer's outer 15%, so its square edge never shows.
    memIn = saturate(min(min(mgr.x, 1.0 - mgr.x), min(mgr.y, 1.0 - mgr.y)) / 0.075);
    float4 mm = FoamMemory.SampleLevel(FoamGridSampler, float2(mgr.y, mgr.x), 0);
    memF = mm.r * memIn;
    memFresh = mm.g * memIn;
}
// ---- end foam memory: read ----
"""
# O2 on the gale rows (inside the gale block): from 32 kn the rows fill in by the streak cover (the rows' 0.40 at 32 kn,
# where the old curve and the new one meet), all of them drawn from about 41 kn; under 32 kn they are as before.
GALE_O2_DENS = """float galeKn = WindP.z / 0.5144;   // O2: not held at 40 kn
    float galeSC = """ + STREAK_COVER.replace("k_", "galeKn") + """;
    galeDens = (FoamMemoryP.y > 0.5 && galeKn > 32.0) ? min(0.402 * galeSC / 0.0758, 1.0) : galeDens;
"""
# ... and past the rows' fill the sea whitens: a mottled floor rising with the streak cover (none under about 39 kn, half
# the sea at 55, all of it at 80). Inside the memory layer the rows give way to it (it draws the streaks there).
GALE_O2_WHITEN = """galeS = max(galeS, FoamMemoryP.y * saturate((galeSC - 0.2) / 0.75) * lerp(0.6, 1.0, smoothstep(0.1, 0.6, cells)) * lerp(0.7, 1.0, foamStreak));
    galeS *= 1.0 - memIn;
"""
FOAM_MEMORY_DRAW = """// ---- Foam memory: draw (docs/foam-memory/; storm O2, O4) ----
// The layer's foam is the share of its 1 m cell under old foam, gathered by the wind into lines along it: drawn as the foam
// texture's strings (the streak channel) cut at the quantile that keeps that share, ragged by the lace, so a cell 30%
// covered shows three tenths of its area as veins along the wind and a full one is white. Where the pattern has faded
// (patFade) the share is drawn as plain cover; near the camera (20-80 m) the strings fade halfway to it (docs/water-facets:
// large straight strings there read as bands). Aged foam's tone, fresher toward the caps' white. Not in the caps' mask:
// the cover tests and -SailingDebugFoam see only the caps, as with the gale rows. Under 0.03 the pattern isn't taken
// (docs/storm-water/foam-cost/): the faint trails of a breeze are drawn as plain cover.
[branch] if (memF > FOAM_SEEN)
{
    float memNear = 0.5 * (1.0 - smoothstep(20.0, 80.0, dist));
    float memQ = 1.0 - memF;
    float memVein = smoothstep(memQ - 0.12, memQ + 0.12, foamStreak) * lerp(0.75, 1.0, smoothstep(0.1, 0.6, lace));
    float memPat = memF > 0.03 ? lerp(memVein, memF, max(patFade, memNear)) : memF;
    float memDrawn = 0.8 * memPat;
    FoamTone = lerp(FoamTone, lerp(0.55, 0.85, saturate(memFresh * 1.5)), saturate((memDrawn - Foam) / max(memDrawn, 1e-3)));
    Foam = max(Foam, memDrawn);
}
// O4: the bubble glow's mask (BUBBLE_GLOW): the layer's freshness, and the near foam grid's recent caps; part of the layer
// (none with -SailingNoFoamMemory, so its stills isolate it).
Bubble = FoamMemoryP.x * step(0.5, FoamMemoryRect.w) * smoothstep(0.1, 0.8, max(memFresh, 0.8 * persist));
// ---- end foam memory: draw ----
"""
# O4 (docs/foam-memory/): the water's albedo where it has just broken: the bubbles scatter the light back after a short
# path, so the body's own colour shows paler, filtered by about 0.9 m of its extinction (the sea's teal turns pale
# turquoise, the lake's silt a paler khaki), never darker than 1.6 times the body. FFoamMemory::BubbleAlbedo and
# BubbleMix mirror it (SailingSim.Visual.FoamMemory.BubbleColour). Its own node on the albedo, before the ruffle darkening
# and the surface's transmission, so the sun glow (which reads the albedo) is untouched.
BUBBLE_GLOW_CODE = """
float3 bub = min(max(1.6 * Albedo.rgb, 0.85 * exp(-0.9 * Ext.rgb)), 0.9);
return lerp(Albedo.rgb, bub, 0.75 * saturate(Bubble));
"""


# Rain hits (docs/rain-hits/, RainHits.h, Bean Dec 8 2026: "visible raindrop hits on the water surface, especially when the
# weather is rainy but not stormy"). Three things by distance, counted from the rain rate (Marshall and Palmer's drop sizes:
# SailingRainHits::HitsPerM2S), not from the rain's 0-1 amount:
#   rings    each drop over about 2 mm leaves a ring of capillary waves that spreads for about a second: two or three sizes
#            of cell (0.35, 0.6, 1 m), a ring in a new place each life, as many cells lit as the rate asks for. Slopes only.
#            They fade with the local wind (full on a calm, half at 7 kn, a fifth at 14: chop hides them) and are added
#            after the glassy calm's smoothing, so a mirror shows them best. Past their reach, or once a pixel is wider
#            than a crest, their slopes become roughness (the matte grey of rained-on water).
#   stipple  every drop over about 1 mm throws up a speck (its crown and jet) for about 70 ms and leaves a pock: 6 cm
#            cells, one or two layers, each on its own turned grid. This is the fizz of steady rain, and it shows in a
#            breeze too. Specks are 4 to 12 mm, most of them small, pale (a tenth to a half foam) and dimmed by the share
#            of the pixel they fill; they stop where a pixel is as long as a cell (the Mac's stills of 2dc9f6e, Dec 9
#            2026: 14 mm full-white discs read as hail, and fell into rows where the pixels were long).
#   far      past where a pixel resolves a speck, their mean cover: a pale veil by the count, not by the rain's amount.
# RainHits: x gain (0: the old rings, -SailingClassicRainHits), y ring hits per m2 per s, z stipple hits per m2 per s,
# w 1 = debug (no wind or footprint fade: is it drawing). RainHitsP: x ring sizes, y ring reach (m), z stipple layers,
# w stipple reach (m): the tier's (SailingRainHits::TierFor). Tools/rain/check_rain_hits.py mirrors this text line for line.
# No ternary between bare literals here (step and lerp instead): DXC types `c ? 0.35 : 0.6` as double, and the Metal
# converter then fails the ray-tracing hit shaders with "Unhandled FP64 usage" (the Mac's cook of c81326c, Dec 9 2026).
RAIN_HITS_CODE = """
float2 rhS = 0.0;
float rhVar = 0.0;
float rainFar = 0.10 * Rain;
float rainMist = 0.0;
float2 rhDx = ddx(p.xy), rhDy = ddy(p.xy);
float rhFoot = max(min(length(rhDx), length(rhDy)), max(length(rhDx), length(rhDy)) / 16.0);
[branch] if (Rain > 0.01 && RainHits.x > 0.0)
{
    float rhKn = rough * 8.0 / 0.5144;
    float rhQuiet = lerp(1.0 / (1.0 + (rhKn / 7.0) * (rhKn / 7.0)), 1.0, step(0.5, RainHits.w));
    float rhOpen = 1.0 - saturate(wakeFoam * 2.0);
    float rhSee = lerp(1.0 - smoothstep(0.012, 0.03, rhFoot), 1.0, step(0.5, RainHits.w));
    float rhDrawn = rhSee * saturate((RainHitsP.y - dist) / (0.5 * RainHitsP.y));
    float rhAmp = 0.34 * RainHits.x * rhQuiet * rhOpen;
    [branch] if (rhDrawn > 0.01)
    {
        for (int rl = 0; rl < 3; rl++)
        {
            [branch] if (rl < RainHitsP.x - 0.5)
            {
                float rk = rl / max(RainHitsP.x - 1.0, 1.0);
                float rc = 0.35 + 0.25 * step(0.25, rk) + 0.4 * step(0.75, rk);
                float rlife = 0.8 + 0.3 * step(0.25, rk) + 0.3 * step(0.75, rk);
                float rshare = lerp(0.6 - 0.2 * step(0.5, rk), 0.5 - 0.2 * step(0.25, rk) - 0.1 * step(0.75, rk), step(2.5, RainHitsP.x));
                float2 rq = p.xy / rc + rl * float2(0.37, 0.61);
                float2 rId = floor(rq);
                float2 rIdW = fmod(rId, 289.0);
                float rt = T / rlife + WHASH(rIdW + rl * float2(17.0, 59.0));
                float rEpoch = fmod(floor(rt), 61.0);
                float rAge = frac(rt);
                float rHa = WHASH(rIdW + float2(rEpoch * 3.0 + 7.0, rEpoch + rl * 31.0));
                float rHb = WHASH(rIdW + float2(rEpoch + 113.0, rEpoch * 5.0 + rl * 13.0));
                float2 rCentre = rId + 0.5 + 0.4 * float2(rHb - 0.5, frac(rHb * 13.1) - 0.5);
                float rHit = step(rHa, rshare * RainHits.y * rc * rc * rlife);
                float2 rOff = (rq - rCentre) * rc;
                float rr = length(rOff);
                float rFront = rc * (0.05 + 0.37 * rAge);
                float rLam = 0.035 + 0.035 * rAge;
                float rEdge = saturate((0.5 - max(abs(rq.x - rId.x - 0.5), abs(rq.y - rId.y - 0.5))) * 10.0);
                float rEnv = saturate(1.0 - abs(rr - rFront) / (1.5 * rLam)) * (1.0 - rAge) * (1.0 - rAge) * smoothstep(0.0, 0.08, rAge);
                float rRing = sin((rr - rFront) * 6.2831853 / rLam) * rEnv * rEdge * rHit;
                rhS += rOff / max(rr, 1e-3) * rRing * rhAmp * rhDrawn;
                rainSplash = max(rainSplash, 0.6 * (1.0 - smoothstep(0.008, 0.02, rr)) * saturate(1.0 - rAge * rlife / 0.08) * rHit * rhDrawn);
            }
        }
    }
    // The rings no pixel resolves (far, or past the tier's reach): their mean square slope as roughness.
    rhVar = 0.009 * RainHits.x * rhQuiet * rhQuiet * rhOpen * saturate(RainHits.y / 20.0) * (1.0 - 0.5 * rhDrawn);
    float rsWide = max(length(rhDx), length(rhDy));
    float rsSee = lerp(1.0 - smoothstep(0.04, 0.09, rsWide), 1.0, step(0.5, RainHits.w));
    float rsDrawn = rsSee * saturate((RainHitsP.w - dist) / (0.25 * RainHitsP.w));
    [branch] if (rsDrawn > 0.01)
    {
        for (int rj = 0; rj < 2; rj++)
        {
            [branch] if (rj < RainHitsP.z - 0.5)
            {
                float2 pTurn = float2(0.8 - 0.52 * rj, 0.6 + 0.36 * rj);
                float2 pq = float2(p.x * pTurn.x - p.y * pTurn.y, p.x * pTurn.y + p.y * pTurn.x) / 0.06 + 5.3 + rj * float2(0.41, 0.73);
                float2 pId = floor(pq);
                float2 pIdW = fmod(pId, 289.0);
                float pt = T / 0.07 + WHASH(pIdW + rj * float2(23.0, 71.0));
                float sEpoch = fmod(floor(pt), 61.0);
                float sAge = frac(pt);
                float sHa = WHASH(pIdW + float2(sEpoch * 5.0 + 3.0, sEpoch + rj * 37.0));
                float sHb = WHASH(pIdW + float2(sEpoch + 131.0, sEpoch * 7.0 + rj * 11.0));
                float2 sCentre = pId + 0.5 + 0.6 * float2(sHb - 0.5, frac(sHb * 17.3) - 0.5);
                float sHit = step(sHa, RainHits.z * 0.0036 * 0.07 / max(RainHitsP.z, 1.0));
                float2 sOff = (pq - sCentre) * 0.06;
                float pr = length(sOff);
                float sSz = frac(sHb * 31.7);
                float sRad = 0.005 + 0.007 * sSz * sSz * sSz;
                float sVis = lerp(saturate(2.0 * sRad / max(rsWide, 1e-4)), 1.0, step(0.5, RainHits.w));
                rainSplash = max(rainSplash, RainHits.x * 0.55 * lerp(0.45, 1.0, sSz) * sVis * (1.0 - smoothstep(0.4 * sRad, sRad, pr)) * (1.0 - sAge) * sHit * rsDrawn);
                float sPock = smoothstep(0.0, sRad, pr) * (1.0 - smoothstep(sRad, 2.2 * sRad, pr)) * sHit;
                rhS += sOff / max(pr, 1e-3) * sPock * 0.6 * RainHits.x * lerp(0.4, 1.0, rhQuiet) * rhOpen * rsDrawn;
            }
        }
    }
    // The small drops' pocks roughen the water whatever the wind (a downpour on a chop is matte, not glossy).
    rhVar += 0.006 * RainHits.x * rhOpen * saturate(RainHits.z / 2000.0);
    // Fizz, past the near specks: the big drops' splashes stand up off the water, so from a low eye they stay about as
    // tall as wide however flat the view. Drawn as dots in the eye's own frame (bearing and drop below the horizon,
    // 0.006 rad cells: about six pixels), from a camera position held in 2 m blocks so a moving boat does not drag them
    // over the water; each lasts 90 ms, so the regrid at a block's edge is one more flicker. As many cells lit as big
    // drops land in the cell's patch of water, to a share that grows with the rate (5% in light rain, 30% in a
    // downpour). The Mac's stills of 6633385 (Dec 9 2026): with only the near specks, windy water in 18 and 50 mm/h
    // looked dry past 10 m and nothing read as a hit from the helm.
    float rfDrawn = saturate((dist - 4.0) / 4.0) * saturate((RainHitsP.w - dist) / (0.25 * RainHitsP.w));
    [branch] if (rfDrawn > 0.01)
    {
        float2 rfRel = p.xy - (floor(cam.xy / 2.0) * 2.0 + 1.0);
        float rfD = max(length(rfRel), 1.0);
        float rfH = max(abs(cam.z - p.z), 0.3);
        float2 fq = float2(atan2(rfRel.y, rfRel.x), rfH / rfD) / 0.006;
        float2 fId = floor(fq);
        float2 fIdW = fmod(fId + 2048.0, 289.0);
        float ft = T / 0.09 + WHASH(fIdW);
        float fEpoch = fmod(floor(ft), 61.0);
        float fAge = frac(ft);
        float fHa = WHASH(fIdW + float2(fEpoch * 5.0 + 3.0, fEpoch + 41.0));
        float fHb = WHASH(fIdW + float2(fEpoch + 151.0, fEpoch * 7.0 + 19.0));
        float2 fC = fId + 0.5 + 0.5 * float2(fHb - 0.5, frac(fHb * 17.3) - 0.5);
        float fHit = step(fHa, min(RainHits.y * 0.09 * 3.6e-5 * rfD * rfD * rfD / rfH, 0.3 * sqrt(saturate(RainHits.y / 300.0))));
        float fSz = frac(fHb * 31.7);
        rainSplash = max(rainSplash, RainHits.x * lerp(0.2, 0.5, fSz) * (1.0 - smoothstep(0.12, 0.3 + 0.15 * fSz, length(fq - fC))) * (1.0 - fAge) * fHit * rfDrawn);
    }
    // Far off the specks are a pale veil by their count (40 in a million of the surface per hit a second, 12% at most).
    rainFar = min(RainHits.z * 4.0e-5, 0.12) * RainHits.x * (1.0 - 0.6 * rsDrawn);
    // Mist (step 2): in a downpour the splashes' spray hangs over the water as a pale haze. From 15 mm/h (1,500 hits) to
    // full at 100 (4,000), gathering with distance (30 m: the first look, at 80 m, showed nothing from a boat, whose
    // water past 80 m is a sliver under the horizon) and only where the eye looks along the water (two thirds of a
    // radian down and it is gone): up close and looking down the hits themselves show. RainLineA.w is its gain.
    float rmLow = saturate(1.0 - 1.5 * abs(cam.z - p.z) / max(dist, 1.0));
    rainMist = 0.22 * RainLineA.w * RainHits.x * saturate((RainHits.z - 1500.0) / 2500.0) * (1.0 - exp(-dist / 30.0)) * rmLow;
    rainFar += rainMist;
}
"""

# The foam grid remembers the actual track. Work in world metres so the
# broken foam left behind stays behind through a turn. Only the bow seam
# and the first roll off each quarter are attached to the moving hull.
HULL_WASH = """
    [branch] if (detailK > 0.0 && WakeFlow.y > 0.45 && HullClipD.z > 0.65)
    {
        float drive = smoothstep(0.45,3.25,WakeFlow.y);
        float fast = smoothstep(0.16,0.42,WakeFlow.y * rsqrt(max(9.81*WakeFlow.w,1.0)));
        float active = detailK * smoothstep(0.65,0.90,HullClipD.z);
        float alongHull = saturate((hbx - HullClipRect.x) / HullClipRect.z);
        float ahead = smoothstep(0.54,0.91,alongHull);
        float wetted = saturate(1.0 - abs(gap) / (0.075 + 0.105*drive));
        wetted *= smoothstep(-0.09,0.04,min(side,hc.a-hout.x)) * smoothstep(-0.055,0.0,gap);
        float bowRoll = wetted * (0.32 + 0.68*ahead);
        // A pair of curling shoulders shed from the transom, narrowing and
        // widening with heel and leeway. Hand off to the solver within seconds.
        // Select the nearest canoe, including a lifted one (its wet
        // fraction suppresses the wake instead of borrowing its neighbour's).
        float4 hull = WakeHull0;
        if (WakeHull1.z > 0.0 && abs(hby-WakeHull1.y) < abs(hby-hull.y)) hull = WakeHull1;
        if (WakeHull2.z > 0.0 && abs(hby-WakeHull2.y) < abs(hby-hull.y)) hull = WakeHull2;
        float aftM = hull.x - hbx;
        float dx = max(0.0,aftM);
        float breadth = clamp(hull.z/0.58,0.34,3.5);
        float lateral = hby - hull.y + dx*clamp(WakeFlow.z,-0.28,0.28);
        float qWidth = hull.z + lerp(0.095,0.21,saturate(breadth))*dx + 0.10*breadth*(hn-0.5);
        float edgeD = abs(lateral) - qWidth;
        float qFade = smoothstep(-0.26,0.20,aftM) * (1.0-smoothstep(0.0,1.1+1.5*WakeFlow.y,dx))
                    * (1.0-smoothstep(0.12,0.38,alongHull));
        float edgeK = exp2(-abs(edgeD)/(0.085*breadth+0.032*dx)) * qFade;
        float boil = qFade * saturate(1.0 - abs(lateral)/(qWidth+0.1));
        float roll = max(bowRoll, hull.w*max(edgeK, 0.47*boil));
        float2 sideDir = sign(lateral)*HullClipC.xy;
        float2 rollSlope = -sideDir * (0.12*edgeK*clamp(edgeD*11.0,-1.0,1.0) + 0.09*bowRoll);
        sx += active * drive * hull.w * rollSlope.x;
        sy += active * drive * hull.w * rollSlope.y;
        float broken = saturate((0.62*hn + bubbles - 0.24)*1.75);
        float spray = (0.30+0.70*broken) * (0.65+0.55*fast);
        hullFoam = lerp(hullFoam,max(0.56*hull.w*hullFoam,roll*drive*spray),active);
        WashAir = max(WashAir,active*drive*max(0.84*roll,0.74*hull.w*boil));
    }
"""

# docs/rain-hits/ (step 2), the rain line: where a front carries the rain (a storm, a squall) the rain is local. RainLine is
# the front's travel (x, y: map frame), the edge's place along it (z, m) and its half width (w, m; 0 = no line: one rain
# for the whole water, as before); RainLineA and RainLineB are the rain before and past the edge (x the amount, y the ring
# hits, z the stipple hits: SailingRainLine::FitRainLine, AWaterSurface). Everything after this reads the local rain: the
# hits, the matte water, the calm's smoothing, the veil. Mirrored by SailingRainLine::Amount and check_rain_hits.py.
RAIN_LINE_CODE = """
float rlT = smoothstep(-max(RainLine.w, 1.0), max(RainLine.w, 1.0), dot(p.xy, RainLine.xy) - RainLine.z);
float rlOn = step(0.5, RainLine.w);
Rain = lerp(Rain, lerp(RainLineA.x, RainLineB.x, rlT), rlOn);
RainHits.yz = lerp(RainHits.yz, lerp(RainLineA.yz, RainLineB.yz, rlT), rlOn);
"""

V4_SHADE = HASH12_HLSL + """
FoamTone = 1.0;
WakeBubble = 0.0;
WashAir = 0.0;
Bubble = 0.0;   // docs/foam-memory/ (O4): how freshly the water broke here, for BUBBLE_GLOW
float3 p = P * 0.01;
float3 cam = Cam * 0.01;
float dist = distance(p.xy, cam.xy);
""" + RAIN_LINE_CODE + """float detailK = WakeFlow.x * (1.0 - smoothstep(35.0,110.0,dist / clamp(WakeFlow.w/10.0,1.0,2.5))) * (1.0 - StormWater.x);
float fade = saturate(1.0 - dist / Fade);
// The long waves, from the vertices (V4_WPO).
float sx = LongN.x, sy = LongN.y;
float J = LongN.z;
// Storm water look (docs/blow-sea/, sailing-feedback #27): StormWater.x is 0 below 18 kn of the air's mean wind and 1 from
// 26 kn (AWaterSurface; 0 with -SailingClassicStormWater), .y the sea's significant height here. The long waves' faces
// are tilted a little further in the normal (not in the mesh): the faces toward the camera reflect less of the storm's
// sky and those away from it more, so the sea reads as waves, not as a slate.
sx *= 1.0 + STORM_FACE_TILT * StormWater.x; sy *= 1.0 + STORM_FACE_TILT * StormWater.x;
// Cat's paws: the wind's surface roughness map (local wind relative to 15 kn), against the sea's mean wind (WindP.z, what
// the drawn waves were grown for). In a lee (the shelter map, a puff's edge) the short waves and ripples the local wind
// raises are smaller.
// W2: the two-level wind map (AWaterSurface: near 3.2 km round the boat, far 16 km; both wrap-around, sampled at the
// world position over their size). Each fades into the coarser one towards its edge, the far one into the sea's mean
// wind (WindP) beyond. R: the roughness the water shows (x 2.5 = local wind / 8 m/s); G, B: the local downwind direction;
// A: the slow wind (x 20 m/s), for slicks and windrows.
// docs/lake-streaks/: each map is refreshed a strip at a time, a whole pass every 0.8 s (1.6 s on Ultra); drawn as it
// was written, puffs, lulls and the ripples' direction moved in ticks. AWaterSurface now keeps the last two whole passes
// and WindBlend (x near, y far) slides from the older to the newer on the render clock. Both read through their map's
// own sampler (no extra sampler slots).
float4 wNear = lerp(GustPrev.SampleLevel(GustSampler, p.xy / GustRect.z, 0), Gust.SampleLevel(GustSampler, p.xy / GustRect.z, 0), WindBlend.x);
float4 wFar = lerp(WindFarPrev.SampleLevel(WindFarSampler, p.xy / WindFarRect.z, 0), WindFar.SampleLevel(WindFarSampler, p.xy / WindFarRect.z, 0), WindBlend.y);
float2 eN = abs(p.xy - GustRect.xy) / (0.5 * GustRect.z);
float2 eF = abs(p.xy - WindFarRect.xy) / (0.5 * WindFarRect.z);
float4 wMean = float4(WindP.z / 20.0, 0.5 + 0.5 * WindP.x, 0.5 + 0.5 * WindP.y, WindP.z / 20.0);
float4 wFarMean = lerp(wMean, wFar, 1.0 - smoothstep(0.75, 0.95, max(eF.x, eF.y)));
// (The roughness and direction hand off over the near map's outer half: over its outer 20% the two maps' different
// readings of the wind drew the map's square edge 1.6 km out as a line in the glint, seen from 300 m.)
float4 wMap = lerp(wFarMean, wNear, 1.0 - smoothstep(0.5, 0.95, max(eN.x, eN.y)));
float rough = wMap.r * 2.5;
float2 ldir = normalize(wMap.gb * 2.0 - 1.0 + float2(1e-4, 0.0));
// W2 follow-up (Mac gate, 7 kn from 300 m): the slow wind that switches slicks and windrows on hands over from the near
// map to the far one over most of the near map's half-width, not its outer 20%. The two levels read the wind differently
// (the full wind against the readable one), and at 7 kn the slow wind sits on the slick threshold, so a hand-off over
// 300 m drew the slicks starting along a sharp line 1.2-1.5 km out.
float slowMs = lerp(wFarMean.a, wNear.a, 1.0 - smoothstep(0.3, 0.92, max(eN.x, eN.y))) * 20.0;
float2 guv = p.xy / GustRect.z;
float gustRatio = (rough * 8.0) / max(WindP.z, 1.0);
float calm = saturate(0.25 + 0.75 * gustRatio);
// Heavy rain beats down the short waves (and greys the surface: below).
calm *= 1.0 - 0.5 * Rain;
// The shore: depth from the shore map (deep where it doesn't reach).
float2 su = (p.xy - ShoreRect.xy) / ShoreRect.z;
// (The shore map: R depth, G seconds a wave takes from here to the waterline, B and A the way it travels, north and
// east: AWaterSurface::BuildShoreField, docs/shore-wash/.)
float4 sm = float4(100.0, 0.0, 0.0, 0.0);
[branch] if (ShoreRect.w > 0.0 && all(su > 0.0) && all(su < 1.0)) sm = ShoreMap.SampleLevel(ShoreMapSampler, float2(su.y, su.x), 0);
float sd = sm.r;
// Shore depth in metres. Only lift the sediment colour in the last
// metre of water, fading out before the shore map loses detail.
ShoalLight = (1.0 - smoothstep(0.10,1.10,sd)) * (1.0 - smoothstep(65.0,155.0,dist));
// The wave field includes shoaling against man-made objects. Only the
// terrain depth belongs in the optical path through the water column.
float shoreRange = (1.0 - smoothstep(60.0,145.0,dist)) *
    smoothstep(0.0,0.025,min(min(su.x,su.y),min(1.0-su.x,1.0-su.y)));
float bankK = 0.0, rockK = 0.0, dockK = 0.0;
BedClear = 0.0;
[branch] if (sd < 2.2 && shoreRange > 0.0 && any(ShoreResponse > 0.0))
{
    float4 site = ShoreContacts.SampleLevel(ShoreMapSampler,su.yx,0);
    float nearK = shoreRange * (1.0 - smoothstep(1.55,2.2,sd));
    dockK = nearK * max(site.g,0.81*site.a) * ShoreResponse.b;
    rockK = nearK * site.b * ShoreResponse.a;
    float bed = (1.0 - smoothstep(0.16,1.52,site.r)) * (1.0 - max(site.g,site.a));
    bankK = nearK * bed * ShoreResponse.r;
    BedClear = nearK * bed * ShoreResponse.g;
    ShoalLight = lerp(ShoalLight,bed,nearK);
}
float2 shoreMargin = min(su, 1.0 - su);
float shoreEdge = min(shoreMargin.x, shoreMargin.y);
float bankFade = ShoreRect.w > 1.5 ? smoothstep(0.0, 0.18, shoreEdge) : 1.0;
float shoal = saturate(1.0 - sd / 2.0) * saturate(sd / 0.1);
// W4: shoaling waves break where they are high for the depth (McCowan: H over about 0.78 d), not wherever the bed is near:
// the marina's shallow slips folded into "caps" at 6 kn (white water round the docks in the slip view). The fold the shoal adds
// comes in with the wind, over the same 7.2-16 kn as the whitecaps' onset (#76), when the lake's sea is high enough to break
// in a metre or two of water.
float shoalBreak = bankFade * shoal * smoothstep(3.7, 8.2, WindP.z);
// Short waves and ripples: slopes for the normals, the Jacobian for the foam. Mip-mapped and filtered by the hardware
// (anisotropic at grazing angles), so they never sparkle in the distance; the slope variance a mip averages away (the
// textures carry the squared slopes too: LEAN mapping) becomes roughness, so the sun's glitter path keeps its width.
float2 duv = float2(p.y, p.x) / DetailP.x + 0.5 / 128.0;
float capW = 0.0;
float4 da = Texture2DSample(DetailA, DetailASampler, duv);
float4 db = Texture2DSample(DetailB, DetailBSampler, duv);
// W3: the chop as its fetch grew it here (the ripples below are the local wind's).
""" + SEA_SHORT + """
float chopK = calm * SShort;
sx += db.r * chopK; sy += db.g * chopK;
float jd = lerp(1.0, da.a, min(chopK, 2.0));
float slopeVar = (max(db.b - db.r * db.r, 0.0) + max(db.a - db.g * db.g, 0.0)) * chopK * chopK;
// docs/chop-cascades/: the long chop's slopes (turned back into the map frame) and its fold, which the caps read with the
// chop's: the two tiles' folds never line up, so neither do the caps.
float jB = 1.0;
[branch] if (DetailQ.w > 0.0)
{
    float2 lq = float2(DetailQ.y * p.x + DetailQ.z * p.y, -DetailQ.z * p.x + DetailQ.y * p.y);
    float2 lduv = float2(lq.y, lq.x) / DetailQ.x + 0.5 / 128.0;
    float4 dd = Texture2DSample(DetailD, DetailDSampler, lduv);
    float4 de = Texture2DSample(DetailE, DetailESampler, lduv);
    sx += (DetailQ.y * de.r - DetailQ.z * de.g) * chopK;
    sy += (DetailQ.z * de.r + DetailQ.y * de.g) * chopK;
    slopeVar += (max(de.b - de.r * de.r, 0.0) + max(de.a - de.g * de.g, 0.0)) * chopK * chopK;
    jB = lerp(1.0, dd.a, min(chopK, 2.0));
    jd *= jB;
}
if (DetailP.w > 0.0)
{
    // W2: the ripples face the local wind, not the sea's. The ripple tile (its spectrum faces the sea's wind) is sampled
    // in two frames turned by the 15 degree steps either side of the local turn, and their slopes turned back into the
    // world and blended. A frame turned about the world origin is seamless in itself, and the turn changes over hundreds
    // of metres, so the blend doesn't show. The chop stays the sea's: it doesn't turn with a single puff.
    float2 gd = normalize(WindP.xy + float2(1e-4, 0.0));
    float turn = atan2(gd.x * ldir.y - gd.y * ldir.x, dot(gd, ldir));
    float kf = turn / 0.2618;
    float k0 = floor(kf);
    float2 rsum = float2(0.0, 0.0);
    float rvar = 0.0;
    // docs/near-water/: the capillary-gravity wavelets (2-10 cm, CapillaryB) near the camera, in the same turned frames
    // (they face the local wind too), full to CapillaryP.y metres and faded out by .z.
    capW = CapillaryP.w * (1.0 - smoothstep(CapillaryP.y, CapillaryP.z, dist));
    float2 csum = float2(0.0, 0.0);
    float cvar = 0.0;
    for (int k = 0; k < 2; k++)
    {
        float a = (k0 + k) * 0.2618;
        float ca = cos(a), sa = sin(a);
        float2 q = float2(ca * p.x + sa * p.y, -sa * p.x + ca * p.y);
        float4 rb = Texture2DSample(RippleB, RippleBSampler, float2(q.y, q.x) / DetailP.y + 0.5 / 64.0);
        float wgt = k == 0 ? 1.0 - (kf - k0) : kf - k0;
        rsum += float2(ca * rb.r - sa * rb.g, sa * rb.r + ca * rb.g) * wgt;
        rvar += (max(rb.b - rb.r * rb.r, 0.0) + max(rb.a - rb.g * rb.g, 0.0)) * wgt;
        [branch] if (capW > 0.0)
        {
            float4 cb = Texture2DSample(CapillaryB, CapillaryBSampler, float2(q.y, q.x) / CapillaryP.x + 0.5 / 64.0);
            csum += float2(ca * cb.r - sa * cb.g, sa * cb.r + ca * cb.g) * wgt;
            cvar += (max(cb.b - cb.r * cb.r, 0.0) + max(cb.a - cb.g * cb.g, 0.0)) * wgt;
        }
    }
    sx += (rsum.x + csum.x * capW) * calm; sy += (rsum.y + csum.y * capW) * calm;
    slopeVar += (rvar + cvar * capW) * calm * calm;
}
float far = saturate((dist - 0.5 * DetailP.z) / (2.0 * DetailP.z));
// Storm water step 1: past the mesh's fade (WaveFadeMeters) the long waves' slopes are gone from the normal, and the far
// water was a flat mirror under the far caps. Their slope variance stays as roughness instead (LEAN, as the chop's and the
// ripples' mips do): about a third of Cox and Munk's mean square slope for the sea's mean wind (the gravity waves the mesh
// draws near), faded in as the mesh's waves fade out.
slopeVar += (1.0 - fade) * 0.35 * (0.003 + 0.00512 * WindP.z) * calm;
// The boats' own waves: slopes by finite differences, and their foam.
// docs/wake-blend/: two of the grid's 30 Hz steps blended on the render clock (WakeBlend toward the newer, WakeGrid), each
// read through its own rect; outside a grid a step reads as flat water (height 0, fold 1). Its slopes are each step's own
// (in metres of its cells) before the blend.
float2 wg = (p.xy - WakeGridRect.xy) / WakeGridRect.z;
float2 wgp = (p.xy - WakeGridRectPrev.xy) / WakeGridRectPrev.z;
bool wkInN = all(wg > 0.001) && all(wg < 0.999);
bool wkInP = WakeBlend < 0.999 && all(wgp > 0.001) && all(wgp < 0.999);
float wakeFoam = 0.0;
float wakeSlick = 0.0;
[branch] if (wkInN || wkInP)
{
    float4 c = float4(0.0, 0.0, 0.0, 1.0);
    float2 hs = 0.0;
    [branch] if (wkInN)
    {
        float e = 1.0 / WakeGridRect.w;
        float2 uv = float2(wg.y, wg.x);
        c = WakeGrid.SampleLevel(WakeGridSampler, uv, 0);
        hs = float2(WakeGrid.SampleLevel(WakeGridSampler, uv + float2(0.0, e), 0).r - WakeGrid.SampleLevel(WakeGridSampler, uv - float2(0.0, e), 0).r,
                    WakeGrid.SampleLevel(WakeGridSampler, uv + float2(e, 0.0), 0).r - WakeGrid.SampleLevel(WakeGridSampler, uv - float2(e, 0.0), 0).r)
             / (2.0 * WakeGridRect.z / WakeGridRect.w);
    }
    [branch] if (WakeBlend < 0.999)
    {
        float4 cp = float4(0.0, 0.0, 0.0, 1.0);
        float2 hsp = 0.0;
        [branch] if (wkInP)
        {
            float ep = 1.0 / WakeGridRectPrev.w;
            float2 uvp = float2(wgp.y, wgp.x);
            cp = WakeGridPrev.SampleLevel(WakeGridPrevSampler, uvp, 0);
            hsp = float2(WakeGridPrev.SampleLevel(WakeGridPrevSampler, uvp + float2(0.0, ep), 0).r - WakeGridPrev.SampleLevel(WakeGridPrevSampler, uvp - float2(0.0, ep), 0).r,
                         WakeGridPrev.SampleLevel(WakeGridPrevSampler, uvp + float2(ep, 0.0), 0).r - WakeGridPrev.SampleLevel(WakeGridPrevSampler, uvp - float2(ep, 0.0), 0).r)
                  / (2.0 * WakeGridRectPrev.z / WakeGridRectPrev.w);
        }
        c = lerp(cp, c, WakeBlend);
        hs = lerp(hsp, hs, WakeBlend);
    }
    wakeSlick = c.b;
    // docs/gpu-water/ part 3: the bubbles under the water: on the main grid, the freshest of her stirred lane (the slick's
    // square: HullFlow::BubblesFromSlick).
    float wakeBubble = 0.6 * saturate(c.b) * saturate(c.b);
    // The fine hull grid (WakeBlend 2: WakeGridPrev, as V4_WPO): its height's slopes, foam and fold instead of the main
    // grid's, and its own bubbles (its B channel); the slick stays the main grid's.
    [branch] if (WakeBlend > 1.5)
    {
        float2 fg = (p.xy - WakeGridRectPrev.xy) / WakeGridRectPrev.z;
        float fe = min(min(fg.x, 1.0 - fg.x), min(fg.y, 1.0 - fg.y)) * WakeGridRectPrev.z;
""" + FINE_WAKE_WEIGHT + """
        [branch] if (fw > 0.0)
        {
            float ef = 1.0 / WakeGridRectPrev.w;
            float2 uvf = float2(fg.y, fg.x);
            float4 cf = WakeGridPrev.SampleLevel(WakeGridPrevSampler, uvf, 0);
            float2 hsf = float2(WakeGridPrev.SampleLevel(WakeGridPrevSampler, uvf + float2(0.0, ef), 0).r - WakeGridPrev.SampleLevel(WakeGridPrevSampler, uvf - float2(0.0, ef), 0).r,
                                WakeGridPrev.SampleLevel(WakeGridPrevSampler, uvf + float2(ef, 0.0), 0).r - WakeGridPrev.SampleLevel(WakeGridPrevSampler, uvf - float2(ef, 0.0), 0).r)
                         / (2.0 * WakeGridRectPrev.z / WakeGridRectPrev.w);
            hs = lerp(hs, hsf, fw);
            [branch] if (WakeBlend > 2.5)
            {
                // Include the derivative of the feather in the surface normal.
                float tShip = saturate(insideM / 3.0);
                float2 qShip = fg - 0.5;
                float2 inward = abs(qShip.x) >= abs(qShip.y) ? float2(-sign(qShip.x), 0.0) : float2(0.0, -sign(qShip.y));
                hs += 2.0 * tShip * (1.0 - tShip) * (cf.r - c.r) * inward;
                // The moving fine grid begins empty. Preserve existing white
                // water from the long-lived main wake without adding it twice.
                cf.g = max(c.g, cf.g);
                cf.b = max(wakeBubble, cf.b);
            }
            c.ga = lerp(c.ga, cf.ga, fw);
            wakeBubble = lerp(wakeBubble, saturate(cf.b), fw);
        }
    }
    WakeBubble = wakeBubble * fade;
    // Bow wave 3 (docs/bow-wave/): her waves' water moves toward their crests (FWakeGrid::Fold, A: the Jacobian of that
    // displacement, under 1 on a crest), so a crest is steeper than the height alone says, by 1 / fold along it, and a
    // trough flatter: sharp crests and rounded troughs, as a real wake has. The fold also joins the long waves' (J), so
    // where her crests cross the chop's they tip it into whitecaps sooner (Jt, the cap table's threshold, the foam's
    // gathering); in flat water her own never fold (0.68 at the lowest at 6 kn).
    float wakeFold = clamp(c.a, 0.05, 2.0);
    float wakeSharp = (1.0 + 0.34*detailK) / max(wakeFold, 0.5);
    sx += hs.x * wakeSharp; sy += hs.y * wakeSharp;
    J *= wakeFold;
    wakeFoam = c.g;
}
FAR_WAKE_BLOCK
float om = 0.0;
[branch] if (OceanP.z > 0.0)
{
    float2 mr = (p.xy - OceanMaskRect.xy) / OceanMaskRect.zw;
    om = (all(mr >= 0.0) && all(mr <= 1.0)) ? OceanMask.SampleLevel(OceanMaskSampler, float2(mr.y, mr.x), 0).r : 1.0;
}
// W2 (the gulf-swell handoff): the FFT ocean only where the mask lets the open sea in.
[branch] if (om > 0.001)
{
    float of = om * saturate(1.0 - dist / OceanP.w);
    // docs/big-seas/: OceanA is the ladder's atlas then, already in LongN from the vertices.
    float4 oa = OceanP.z > 1.5 ? 0.0 : OceanA.SampleLevel(OceanASampler, float2(p.y, p.x) / OceanP.x + 0.5 / 64.0, 0);
    float4 ob = OceanB.SampleLevel(OceanBSampler, float2(p.y, p.x) / OceanP.y + 0.5 / 64.0, 0);
    sx += (oa.g + ob.g) * of; sy += (oa.b + ob.b) * of;
}
// Rain: rings spreading from drops, a fresh set every few tenths of a second in each 40 cm cell, by the rain rate.
// Storm look 3 (docs/storm-look/): and the splash each drop throws up as it lands (its crown and the jet after it, a
// centimetre or two across, gone in a tenth of a second) before its ring spreads: a white speck at the ring's centre for
// the first 8% of its life, plus a finer, denser set of splashes alone (15 cm cells, three a second) within 30 m. In a
// downpour the near water fizzes white (V4 drew rings only: the sea in a 50 mm/h core read as wet glass). Drawn as foam
// (rainSplash, faded by the pixel's footprint below).
float rainSplash = 0.0;
[branch] if (Rain > 0.01 && RainHits.x <= 0.0 && dist < 80.0)
{
    for (int layer = 0; layer < 2; layer++)
    {
        float2 q = p.xy / 0.4 + layer * 0.37;
        float2 cellId = floor(q);
        float rnd = WHASH(fmod(cellId, 289.0) + layer * float2(17.0, 59.0));
        float2 centre = cellId + 0.5 + 0.35 * float2(frac(rnd * 13.1) - 0.5, frac(rnd * 7.7) - 0.5);
        float life = frac(T * 1.6 + rnd);
        float2 off = q - centre;
        float r = length(off);
        float hit = step(rnd, Rain * 1.2);
        float ring = sin((r - life * 0.55) * 50.0) * saturate(1.0 - abs(r - life * 0.55) * 8.0) * (1.0 - life) * hit;
        float2 g = off / max(r, 1e-3) * ring * 0.35;
        sx += g.x; sy += g.y;
        rainSplash = max(rainSplash, (1.0 - smoothstep(0.02, 0.05, r)) * saturate(1.0 - life / 0.08) * hit);
    }
    [branch] if (dist < 30.0)
    {
        float2 qs = p.xy / 0.15 + 5.3;
        float2 sId = floor(qs);
        float sr = frac(sin(dot(sId, float2(39.3468, 11.1351))) * 24634.6345);
        float2 sc = sId + 0.5 + 0.4 * float2(frac(sr * 17.3) - 0.5, frac(sr * 5.9) - 0.5);
        float sl = frac(T * 3.0 + sr * 7.1);
        rainSplash = max(rainSplash, (1.0 - smoothstep(0.05, 0.12, length(qs - sc))) * saturate(1.0 - sl / 0.12) * step(sr, Rain * Rain));
    }
}
// docs/rain-hits/: the hits by the rain's rate (rings, stipple, the far veil); RainHits.x 0 keeps the block above.
""" + RAIN_HITS_CODE + """""" + TOUCH_RINGS + """// Whitecaps: where the crests fold (the Jacobian of the choppy waves drops under 0.6), as many as the Monahan
// law gives for the wind (SailingSim.Visual.Whitecaps); the foam they leave lingers on the back of the wave in
// streaks along the wind, and breaks up as it fades.
// Shoaling waves steepen; in the last half metre they die on the beach.
float2 preShoreSlope = float2(sx, sy);
sx *= (1.0 + 0.6 * shoal) * saturate(sd / 0.4 + 0.2); sy *= (1.0 + 0.6 * shoal) * saturate(sd / 0.4 + 0.2);
""" + shore_wash.WATER_PIXEL + shore_wash.BEACH_PIXEL + """
sx = lerp(preShoreSlope.x, sx, bankFade);
sy = lerp(preShoreSlope.y, sy, bankFade);
swLap *= bankFade;
float Jt = J * jd - 0.25 * shoalBreak;
// W0: the threshold moves so coverage follows Monahan's law for the local wind against the mean (caps gather in puffs and
// thin in lulls) times the water body's share (WindP.w: fresh water 0.4); AWaterSurface::WhitecapThreshold mirrors it.
// W8: the threshold is solved on the sea being drawn (CapCal: the threshold that caps Monahan's cover for the mean wind
// times the body's share, and its shift per e-fold; AWaterSurface, FWaveDetail::CapThreshold): fitted to one sea, it
// capped the lake's shorter-fetch sea at a fraction of its share. Until the first solve, the fit on the test's sea
// (AWaterSurface::FoamThresholdAt, CapSlopeAt). The FoamThreshold parameter is an offset from its default 0.6.
float meanKn = clamp(WindP.z / 0.5144, 4.0, 40.0);
bool solved = CapCal.y > 0.0;
float capGain = (solved ? 1.0 : WindP.w) * pow(clamp(gustRatio, 0.05, 4.0), 3.41);
float capSlope = solved ? CapCal.y : 0.018 * pow(meanKn / 10.0, 1.25);
// By the mesh's vertex spacing here (V4_WPO: max(0.5, dist / 64)): the long waves' fold fades with it.
float spK = clamp(log2(max(dist / 64.0, 0.5) / 0.5), 0.0, 3.0);
float capSolved = spK < 1.0 ? lerp(CapCal.x, CapCalFar.x, spK) : (spK < 2.0 ? lerp(CapCalFar.x, CapCalFar.y, spK - 1.0) : lerp(CapCalFar.y, CapCalFar.z, spK - 2.0));
float capBase = solved ? capSolved : 0.63 + 0.083 * exp(-(max(meanKn, 10.0) - 10.0) / 5.0) - 0.042 * exp(-(max(meanKn, 10.0) - 10.0) / 2.0) - 0.03 * max(10.0 - meanKn, 0.0);
// docs/calm-water/: a solved -1 is calm water (FWaveDetail::CapThreshold: nothing breaks); the clamp's 0.3 let the fine
// ripples' folds through as a sprinkle of caps and the foam grid's blocks.
float capThr = (solved && capBase < -0.5) ? -1.0 : clamp(capBase + (FoamThreshold - 0.6) + capSlope * log(max(capGain, 1e-4)), 0.3, 0.85);
// sailing-feedback #30 (docs/near-water-lapping/): the patterns' frame is the sea's mean wind, not the local wind. Every
// pattern below is laid in world coordinates turned to this direction (dot(p.xy, wd)), and p is metres from the map's
// origin, so a direction that changes from place to place multiplies its own change by the distance: the wind map's
// 8-bit direction, bilinear across 12.5 m texels, swung the lace, the lapping and the caps' variation by radians per
// metre a few hundred metres out (chevrons along a wall, a checker under a dock, sharper with AA off). The ripples turn
// to the local wind safely (two fixed frames, blended: above); the foam streaks follow the sea's wind.
float2 wd = normalize(WindP.xy + float2(1e-4, 0.0));
float2 wn = float2(-wd.y, wd.x);
// W8 (docs/water-8/whitecaps): what the camera sees is the cover the test measures. A mip of the chop's Jacobian averages
// toward 1 (flat water), so thresholding it lost every cap from about 40 m out (a 2 m eye's pixel spans several chop
// texels there), and the far fill only began at 150 m: the round 11 lake at 20 kn showed almost no caps while its grid
// measured twice the target. Past the first texels the cover comes from the fold table (DetailC: per texel, how folded
// it is against four thresholds, AWaterSurface::CapTableEntry), whose mips average cover, read at this pixel's threshold
// (AWaterSurface::CapCover). The lace and streak patterns fade to their means before they alias, and the caps no
// longer fade with the long waves (WaveFadeMeters): whitecaps show to the horizon.
// The mip the sampler reads: its short axis, or a sixteenth of its long one (16x anisotropic filtering). Grazing views
// keep a sharp texture far out, and the caps stay discrete there.
float2 fdx = ddx(p.xy), fdy = ddy(p.xy);
float footMip = max(min(length(fdx), length(fdy)), max(length(fdx), length(fdy)) / 16.0);
float useTable = smoothstep(1.0, 2.5, footMip * 128.0 / DetailP.x);
// docs/spray/: the patterns fade by the footprint the anisotropic filter resolves (its short axis, or a quarter of its long
// one), not by its long axis: at a grazing view the long axis is many times the short, and fading by it flattened every
// cap, paw and windrow into a smooth smear from a few boat lengths out. A pattern aliasing along the long axis by up to
// 4x is smoothed by the temporal AA.
float patFade = smoothstep(0.08, 0.3, max(min(length(fdx), length(fdy)), max(length(fdx), length(fdy)) / 4.0));
// Storm water step 2 (docs/storm-water/foam-texture/): the foam's look is one baked texture, T_FoamLace
// (Tools/water/make_foam_texture.py, our own Worley and filtered noise): R lace (a crest's bubble films and holes), G
// streaks (ageing foam drawn into strings along the wind), B cells (the bubbles). It replaces the crossed sines (lace,
// streak x lace, cells), whose products read as a lattice; each channel is histogram-matched to the sine it replaces, so
// every mean below (the crest's 0.92 white, the residue's pattern, the cells' 0.6) is unchanged: FOAM_MEAN.
// Sampled in the local wind's frame (U downwind) with hex tiling (Mikkelsen, JCGT 2022: three taps on a triangle grid,
// each at a random offset, blended so the variance holds) at two scales, the fine one (3.2 m a tile: R and B) and the
// coarse one (12.8 m: G). The foam drifts downwind at 3.5 % of the wind; each tap runs its own 6 s phase (its offset
// redrawn and its weight back to nothing at each phase's start, phases staggered by vertex), so the flow never stretches
// where the wind turns: flow blending with no taps beyond the tiling's. Six taps where the pattern resolves, none where
// it has faded to its means (patFade).
// docs/storm-water/foam-cost/: the six taps cost 0.7-1.0 ms of water on the Mac's High, taken on every pixel near
// enough to resolve the pattern, foam or not. The pattern only ever shapes foam, so it is taken at most once, where foam
// is first drawn: FOAM_PAT, below (the caps, wake, trail or a gale sea; the windrows).
float lace = FOAM_MEAN.x, foamStreak = FOAM_MEAN.y, cells = FOAM_MEAN.z;
bool patDone = false;
#define FX_H2(c_) float2(WHASH(fmod(c_, 289.0)), WHASH(fmod(c_, 289.0) + float2(113.0, 47.0)))
#define FX_TAP(v_, w_, tile_, uv_, gx_, gy_, S_, W1_, W2_) { \
    float ph_ = FX_H2(v_ + 17.3).x; float tt_ = T / 6.0 + ph_; float n_ = floor(tt_); float a_ = tt_ - n_; \
    float2 off_ = FX_H2(v_ + n_ * float2(3.17, 1.93)) * 8.0; \
    float3 c_ = Texture2DSampleGrad(FoamTex, FoamTexSampler, uv_ + off_ - float2(fDrift * a_ / (tile_), 0.0), gx_, gy_).rgb; \
    float W_ = pow(saturate(w_), 4.0) * sin(3.14159265 * a_); \
    S_ += W_ * (c_ - FOAM_MEAN); W1_ += W_; W2_ += W_ * W_; }
#define FX_HEX(tile_, out_) { \
    float2 uv_ = fq / (tile_); float2 gx_ = fgx / (tile_), gy_ = fgy / (tile_); \
    float2 sk_ = float2(uv_.x, -0.57735027 * uv_.x + 1.15470054 * uv_.y) * 3.46410162; \
    float2 b_ = floor(sk_); float3 t_ = float3(sk_ - b_, 0.0); t_.z = 1.0 - t_.x - t_.y; \
    float s_ = step(0.0, -t_.z); float s2_ = 2.0 * s_ - 1.0; \
    float w1_ = -t_.z * s2_, w2_ = s_ - t_.y * s2_, w3_ = s_ - t_.x * s2_; \
    float3 S_ = 0.0; float W1_ = 0.0, W2_ = 0.0; \
    FX_TAP(b_ + float2(s_, s_), w1_, tile_, uv_, gx_, gy_, S_, W1_, W2_); \
    FX_TAP(b_ + float2(s_, 1.0 - s_), w2_, tile_, uv_, gx_, gy_, S_, W1_, W2_); \
    FX_TAP(b_ + float2(1.0 - s_, s_), w3_, tile_, uv_, gx_, gy_, S_, W1_, W2_); \
    out_ = saturate(FOAM_MEAN + S_ / max(sqrt(W2_), 1e-4)); }
#define FOAM_PAT() { patDone = true; float2 fq = float2(dot(p.xy, wd), dot(p.xy, wn)); float2 fgx = float2(dot(fdx, wd), dot(fdx, wn)), fgy = float2(dot(fdy, wd), dot(fdy, wn)); float fDrift = 0.035 * WindP.z * 6.0; float3 fine, coarse; FX_HEX(3.2, fine); FX_HEX(12.8, coarse); lace = fine.r; cells = fine.b; foamStreak = coarse.g; }
// The threshold on the chop's own Jacobian: Jt = J (1 - k (1 - jChop)) - 0.25 shoal.
float kC = max(min(chopK, 2.0), 1e-3);
// (The fold table holds both chops' fold, the long chop's at each texel's place: AWaterSurface's JCapBoth.)
float tC = 1.0 - (1.0 - (capThr + 0.25 * shoalBreak) / max(J, 0.05)) / kC;
float tR = 1.0 - (1.0 - (capThr + 0.08 + 0.25 * shoalBreak) / max(J, 0.05)) / kC;
float crest, residue;
[branch] if (useTable > 0.0)
{
float4 ct = Texture2DSample(DetailC, DetailCSampler, duv);
// docs/far-grain/ C5 (Dec 4 2026, Bean's distant grain): the table is one 23 m tile (the long chop's fold baked at each
// texel's place), fully read from mip 1.3 and still 8 texels a tile at mip 4, so from a high camera most of the sea was one
// stamp repeated every 23 m (and the flecks below inherit it). Past where the table takes over, it is read with hex
// tiling, as the foam lace is (FX_HEX): three taps on a triangle grid about 0.6 of a tile across (at 1.3 tiles, a tile's shift mostly kept the same
// three corners and the cover still correlated 0.45 with itself one tile along; at 0.6, under 0.02), each corner at its own
// random place in the tile, with plain barycentric weights (no variance gain), so the mean cover is exactly the table's.
// Faded in from footprints of 2.5 to 4 texels on views from above (the slope to the pixel 0.02 to 0.05), where the repeat
// shows; on low views only from 8 to 16 texels, so out to a few hundred metres from the helm the caps stay on the crests
// the chop draws there (the table's own places). -SailingClassicFarCaps (FarCaps.x 0) reads the one tile, as before.
float fcTex = footMip * 128.0 / DetailP.x;
float fcHex = FarCaps.x * max(smoothstep(8.0, 16.0, fcTex), smoothstep(2.5, 4.0, fcTex) * smoothstep(0.02, 0.05, (cam.z - p.z) / max(dist, 1.0)));
[branch] if (fcHex > 0.001)
{
    float2 hq = p.xy / (0.6 * DetailP.x);
    float2 hsk = float2(hq.x, -0.57735027 * hq.x + 1.15470054 * hq.y);
    float2 hb = floor(hsk); float3 ht = float3(hsk - hb, 0.0); ht.z = 1.0 - ht.x - ht.y;
    float hs = step(0.0, -ht.z); float hs2 = 2.0 * hs - 1.0;
    float hw1 = -ht.z * hs2, hw2 = hs - ht.y * hs2, hw3 = hs - ht.x * hs2;
    float2 hgx = float2(fdx.y, fdx.x) / DetailP.x, hgy = float2(fdy.y, fdy.x) / DetailP.x;
    #define FC_HOFF(v_) float2(WHASH(fmod(v_, 289.0) + 0.37), WHASH(fmod(v_, 289.0) + float2(71.0, 13.0)))
    float4 hct = hw1 * Texture2DSampleGrad(DetailC, DetailCSampler, duv + FC_HOFF(hb + float2(hs, hs)), hgx, hgy)
               + hw2 * Texture2DSampleGrad(DetailC, DetailCSampler, duv + FC_HOFF(hb + float2(hs, 1.0 - hs)), hgx, hgy)
               + hw3 * Texture2DSampleGrad(DetailC, DetailCSampler, duv + FC_HOFF(hb + float2(1.0 - hs, hs)), hgx, hgy);
    ct = lerp(ct, hct / max(hw1 + hw2 + hw3, 1e-4), fcHex);
}
float4 lct = log(max(ct, 1e-6));   // cover is about exponential in the threshold: interpolate it in log
// (A single texel's cover is a step in the threshold, a coarse mip's about exponential: linear at mip 0, in log from mip
// 3, as AWaterSurface::CapCover.)
float capMip = saturate(log2(max(footMip * 128.0 / DetailP.x, 1.0)) / 3.0);
// The table's thresholds: CapT.x + k CapT.y, k = 0..3 (AWaterSurface::CapTable: centred on the mean wind's threshold).
#define W8_U(t_) (((t_) - CapT.x) / CapT.y)
#define W8_SEL(v_, t_) (W8_U(t_) < 1.0 ? v_.r : (W8_U(t_) < 2.0 ? v_.g : v_.b))
#define W8_SEL2(v_, t_) (W8_U(t_) < 1.0 ? v_.g : (W8_U(t_) < 2.0 ? v_.b : v_.a))
#define W8_W(t_) saturate(W8_U(t_) - clamp(floor(W8_U(t_)), 0.0, 2.0))
#define W8_CAPCOVER(t_) (lerp(lerp(W8_SEL(ct, t_), W8_SEL2(ct, t_), W8_W(t_)), exp(lerp(W8_SEL(lct, t_), W8_SEL2(lct, t_), W8_W(t_))) * step(1.5e-6, W8_SEL2(ct, t_)), capMip) * (W8_U(t_) < 0.0 ? exp(W8_U(t_) * CapT.y / max(capSlope, 0.02)) : 1.0))
// Near, the fold itself (a ramp 0.05 wide centred on the threshold, as the table's entries: AWaterSurface::CapRamp).
// The lace breaks a cap up but keeps most of it white (mean 0.92; was 0.62 with a floor of 0.35): the white area is the
// folded area SailingSim.Visual.Whitecaps holds to Monahan.
crest = lerp(saturate((capThr - Jt) / 0.05 + 0.5), W8_CAPCOVER(tC), useTable);
residue = lerp(saturate((capThr + 0.08 - Jt) / 0.08 + 0.5), W8_CAPCOVER(tR), useTable);
}
else
{
// (Near, the fold alone: the table's branch never runs, so nothing of it can leak into the blend.)
crest = saturate((capThr - Jt) / 0.05 + 0.5);
residue = saturate((capThr + 0.08 - Jt) / 0.08 + 0.5);
}
// Foam the boats make. Its bubble patches are octaves of value noise (0.4 m, 0.14 m and 5 cm, rotated, drifting apart),
// multiplied as the two sines they replace were (mean about 0.25): a product of sines read as a tread-plate lattice in a
// wake seen from above (docs/spray/). Cells wrap every 289 so the hash keeps its precision far from the origin.
#define WB_HASH(c_) WHASH(fmod(c_, 289.0))
#define WB_NOISE(x_) (lerp(lerp(WB_HASH(floor(x_)), WB_HASH(floor(x_) + float2(1.0, 0.0)), smoothstep(0.0, 1.0, frac(x_).x)), \
    lerp(WB_HASH(floor(x_) + float2(0.0, 1.0)), WB_HASH(floor(x_) + float2(1.0, 1.0)), smoothstep(0.0, 1.0, frac(x_).x)), smoothstep(0.0, 1.0, frac(x_).y)))
float2 wb1 = float2(0.8 * p.x - 0.6 * p.y, 0.6 * p.x + 0.8 * p.y) * 2.5 + float2(T * 0.05, 0.0);
float2 wb2 = float2(0.28 * p.x + 0.96 * p.y, -0.96 * p.x + 0.28 * p.y) * 7.1 - float2(0.0, T * 0.09);
float2 wb3 = float2(0.6 * p.x + 0.8 * p.y, -0.8 * p.x + 0.6 * p.y) * 19.0 + float2(T * 0.13, -T * 0.07);
// A third, finer octave (5 cm) laces the patches' edges so the wash isn't round blotches.
float bubbles = saturate(WB_NOISE(wb1) * 1.15 - 0.075) * saturate(WB_NOISE(wb2) * 0.8 + WB_NOISE(wb3) * 0.5 - 0.15);
// docs/wake-foam-cover/: with the spread on (WakeFoamCover 1) her foam is drawn by its square root, as cover: spread thin
// over a wider band (a peak of 0.1 where the stripe was 0.5) it shows as broken patches instead of nothing under the
// threshold below, which takes about 0.4 to show any. 0 (-SailingClassicWakeFoam) draws it as before.
float wakeFoamDrawn = lerp(wakeFoam, sqrt(saturate(wakeFoam)), WakeFoamCover);
float wakeBreak = saturate(wakeFoamDrawn * 2.0 - (1.0 - bubbles) * 1.1) * 0.85;
// The shore's lapping line (lap, below).
// sailing-feedback #30 (docs/near-water-lapping/): only along the waterline itself. Shallower than 35 cm was the whole
// test, so a flat shallow shelf (the bulkhead lot, the bank by the I-30 bridge) drew a lapping band metres wide; its lace
// read as a herringbone along the wall and as blocky grey patches nearer the camera. The distance to the waterline is the
// depth over its slope, from the shore map's own cells (central differences one cell either way: 512 cells, AWaterSurface's
// kShoreRes; land is 0 deep), so the line is held within about a metre of where the depth reaches 0 (a dock's stamp, 0.6 m
// deeper a metre out, keeps its half metre), and a shelf whose depth hardly changes draws none.
float swash = 0.0;
[branch] if (sd < 0.35 && ShoreWash.w < 1.0)   // (with the shore wash on, its travelling foam replaces this line: below)
{
    float se = 1.0 / 512.0;
    float2 suv = float2(su.y, su.x);
    float sgx = ShoreMap.SampleLevel(ShoreMapSampler, suv + float2(0.0, se), 0).r - ShoreMap.SampleLevel(ShoreMapSampler, suv - float2(0.0, se), 0).r;
    float sgy = ShoreMap.SampleLevel(ShoreMapSampler, suv + float2(se, 0.0), 0).r - ShoreMap.SampleLevel(ShoreMapSampler, suv - float2(se, 0.0), 0).r;
    float sSlope = length(float2(sgx, sgy)) / (2.0 * ShoreRect.z * se);
    float toLine = sd / max(sSlope, 0.02);
    swash = saturate(1.0 - sd / 0.35) * (1.0 - smoothstep(0.4, 1.2, toLine)) * saturate(WindP.z / 4.0);
}
float persist = 0.0;
float2 fg = (p.xy - FoamGridRect.xy) / max(FoamGridRect.z, 1.0);
[branch] if (FoamGridRect.w > 0.0 && all(fg > 0.0) && all(fg < 1.0))
    persist = FoamGrid.SampleLevel(FoamGridSampler, float2(fg.y, fg.x), 0).r * saturate(min(min(fg.x, 1.0 - fg.x), min(fg.y, 1.0 - fg.y)) * 12.0);
""" + FOAM_MEMORY_READ + """// docs/storm-water/foam-cost/: the pattern where foam is drawn (a gale sea's streaks are everywhere: galeW, below). Drawn
// means visibly: 1/255 of opacity or more (the residue's ramp, the table's exponential cover and the trail's decay never
// quite reach zero, so "above zero" took the pattern almost everywhere); under that the pattern changes no shown value.
#define FOAM_SEEN 0.004
// (The trail is drawn as 0.85 trail^1.2 at 0.45 of its pattern at least, so it reaches 1/255 from a trail of 0.022, and
// trail <= persist: 0.004 there had kept the taps on wherever the foam grid had held foam at all.)
[branch] if (patFade < 1.0 && (crest > FOAM_SEEN || 0.25 * residue > FOAM_SEEN || wakeBreak > FOAM_SEEN || persist > 0.022
    || meanKn > 24.0 || memF > 0.03)) FOAM_PAT();
float laceE = lerp(lace, 0.09, patFade);   // far: the near caps' mean whiteness (0.92), below
float patternE = lerp(smoothstep(0.55, 0.95, foamStreak), 0.06, patFade);
crest *= saturate(0.8 + 1.3 * laceE);
residue *= patternE * 0.25;
float caps = max(crest, residue);
// Lapping: a line of foam where the wavelets run up the shore, the riprap and the docks, coming and going with them
// (swash, above).
// sailing-feedback #30: broken by the wash's own bubble noise (WB_NOISE: soft value noise at 0.4 m, 0.14 m and 5 cm), not
// the foam texture's lace. The lace's thin bubble films, multiplied in and also shifting the lapping's phase (which
// multiplied their frequency), aliased a metre from the camera into a herringbone along a wall and a checker under a dock.
float lap = swash * saturate(0.35 + 0.65 * sin(T * 1.7 + dot(p.xy, wd) * 1.3 + bubbles * 2.5)) * (0.45 + 0.55 * bubbles);
""" + shore_wash.WATER_LAP + shore_wash.CONTACT_WASH + """
// Keep a little white water under the lace when its individual bubbles are subpixel.
lap = max(lap, beachCover * bankFade * (0.36 + 0.46 * bubbles));
// Heavy rain: splashes and mist grey the surface.
// W4 (docs/water-4): how the foam is drawn, not how much there is (caps is the mask the tests and -SailingDebugFoam
// measure; it is not touched here). Drawn straight as opacity over albedo 0.85, a cap at 0.3-0.5 cover read nearly as
// white as a solid one, flat to its edge: the decal look. Real foam isn't one white: an active crest is dense bubbly white
// (reflectance about 0.5-0.6, Frouin, Schwindling and Deschamps 1996), the residue it leaves is thin and dimmer (about
// half; Koepke 1984's effective whitecap albedo is 0.22 across both), and both break into cells. So:
// - FoamTone scales the foam's white: 1 on an active crest, 0.5 on residue, broken by bubble cells (0.7-1);
// - the opacity follows cover to the power 1.5, so a pixel half covered is a third opaque and only the dense core of a cap
//   is solid white; its edge thins out instead of stopping.
float fresh = saturate(crest / max(caps, 1e-3));
float cellsE = lerp(cells, 0.25, patFade);
// A cap's interior isn't solid either: bubble cells and the gaps between them (opacity 0.4-1 by cell), and its edge feathers
// over a wider fold ramp (0.15 of J against the mask's 0.05) so the outline thins out instead of stopping.
float soft = saturate((capThr - Jt) / 0.15 + 0.35) * (1.0 - useTable) + crest * useTable;
// Storm look 1 (docs/storm-look/whitecaps/; sailing-feedback #24: the caps read as crackled white plates, all one size,
// with no streaks). A whitecap has a life (Monahan and Lu 1990's stage A and B; Callaghan, de Leeuw, Cohen and O'Dowd 2008
// from video): the active crest is a dense, bright heap of bubbles; the patch it leaves opens into lace, holes growing as
// it thins; the last of it is drawn out by the wind into strings and dissolves. And breakers come in a wave group's
// highest waves (Banner, Babanin and Young 2000), so they gather: bigger and longer-lived at a group's peak, smaller
// between. Only how the foam is drawn changes: crest, residue and caps, the mask the cover tests and -SailingDebugFoam
// measure, are untouched. FoamLife 0 is the look before (-SailingClassicFoam compares).
// - capVar: a group's breakers against their neighbours' (0..1): value noise on two scales, the group's (90 m along the
//   wind by 50 m, moving downwind at the group's speed, half the chop's phase speed of about 0.4 U) and the cap's own (12 m);
//   it moves the drawn edge by STORM_CAP_VARY of the cover's e-fold either way (drawn cover e^+-0.8), never the mask;
// - capAge: only the deepest part of a fold is the active crest. The age is 0 two e-folds of cover inside the threshold
//   (capDepth 1), climbs to STORM_CAP_RIM at the drawn edge and is 1 in the residue. Holes open in the lace as it ages (the
//   lace channel's low values first: a growing network of films): STORM_FOAM_HOLES (0.3 opens about half) times 0.6-1.4,
//   more on a small cap, and never less than STORM_CAP_CORE of that even in the core, so no cap is a solid plate;
// - the drawn edge is ragged: the lace moves it by STORM_CAP_RAG of J (mean 0, so the drawn cover stays);
// - the core's opacity follows the marbling gently (0.7-1), not the old 0.4-1 by cell, whose dark veins drew the crackle.
// (The first cut aged a cap only at its feathered rim: BEN-PC's 4K stills showed smooth, solid white plates, the
// offline preview in docs/storm-look/whitecaps/ the same; this is the revision it chose.)
float capVar = saturate(0.6 * WB_NOISE(float2((dot(p.xy, wd) - 0.2 * WindP.z * T) / 90.0, dot(p.xy, wn) / 50.0) + 41.0)
    + 0.4 * WB_NOISE(float2(dot(p.xy, wd) - 0.4 * WindP.z * T, dot(p.xy, wn)) / 12.0 + 17.0));
float capVarS = FoamLife * (2.0 * capVar - 1.0) * STORM_CAP_VARY * capSlope;
float capRag = FoamLife * STORM_CAP_RAG * (lace - 0.25) * (1.0 - patFade);
float laceF = saturate(0.8 + 1.3 * laceE);
float crestV = crest + (1.0 - useTable) * (saturate((capThr + capVarS + capRag - Jt) / 0.05 + 0.5) - saturate((capThr - Jt) / 0.05 + 0.5)) * laceF;
float softV = saturate((capThr + capVarS + capRag - Jt) / 0.15 + 0.35) * (1.0 - useTable) + crest * useTable;
float capDepth = saturate((capThr + capVarS - Jt) / (2.0 * max(capSlope, 0.01)));
float capAge = saturate(1.0 - fresh + STORM_CAP_RIM * (1.0 - capDepth) * (1.0 - capDepth) * (1.0 - useTable));
float holeT = STORM_FOAM_HOLES * lerp(STORM_CAP_CORE, 1.0, capAge) * lerp(1.4, 0.6, capVar);
float capLace = smoothstep(holeT - 0.05, holeT + 0.05, lace + 0.02);
float capOpenNew = lerp(lerp(0.7, 1.0, smoothstep(0.03, 0.4, cellsE)) * capLace, lerp(0.9, 0.55, capAge), patFade);
float capOpenOld = lerp(lerp(0.4, 1.0, smoothstep(0.15, 0.75, cells)), 0.6, patFade);
FoamTone = lerp(0.5, 1.0, fresh) * lerp(0.7, 1.0, saturate(cellsE * 2.0));
FoamTone = lerp(FoamTone, lerp(0.5, 1.0, fresh) * lerp(lerp(0.85, 1.0, saturate(cellsE * 2.0)), lerp(0.7, 1.0, saturate(cellsE * 2.0)), capAge), FoamLife);
FoamTone = lerp(FoamTone, 1.0, saturate(wakeBreak * 2.0) * (1.0 - saturate(caps * 4.0)));   // boats' wash: fresh foam
// W4 step 2: the foam a cap leaves behind (AWaterSurface's foam grid, FoamGridRect: x0, y0, size m, on). It decays on
// Monahan's residual-whitecap timescale and drifts downwind on the worker, so a cap that has stopped breaking leaves a
// thinning, streaked patch instead of vanishing. Drawn thin and lacy along the wind, at the residue's tone.
float trail = saturate(persist - max(caps, wakeBreak));   // what outlives the cap or the boat's wash
// docs/water-facets: near the camera, where the boat's trail is most of the foam, the trail's streak and lace-hole patterns fade
// to their means: drawn large and bright there, their straight features read as parallel bands and outlined blocks (Hobie stern).
float trailNearFade = (1.0 - smoothstep(20.0, 80.0, length(p.xy - cam.xy))) * saturate(trail / max(trail + caps + wakeBreak, 1e-3));
foamStreak = lerp(foamStreak, FOAM_MEAN.y, trailNearFade);
// Storm look 1: stage B. The grid fades the foam as exp(-t / 4 s), so the trail's value is its age: just off the crest
// (near 1) it is lace with small holes, the holes grow as it fades, and from about half its life it is strings along the
// wind (the streak channel, thinning as it goes) that dissolve. A group's bigger breakers leave foam that lasts longer.
float trailAge = saturate((1.0 - trail) * lerp(1.3, 0.8, capVar));
float trString = smoothstep(0.25, 0.85, trailAge);
float trHole = STORM_FOAM_HOLES * lerp(0.5, 1.6, trailAge);
float trStrT = lerp(0.03, 0.3, trailAge);
float trPat = lerp(lerp(smoothstep(trHole - 0.06, trHole + 0.06, lace), 1.0 - trHole, trailNearFade) * lerp(0.75, 1.0, smoothstep(0.03, 0.4, cells)),
    smoothstep(trStrT, trStrT + 0.12, foamStreak), trString);
float trailOld = lerp(0.45, 1.0, smoothstep(0.3, 0.85, lerp(foamStreak, 0.5, patFade)));
float trailDrawn = pow(trail, 1.2) * 0.85 * lerp(trailOld, lerp(trPat, lerp(0.6, 0.25, trString), patFade), FoamLife);
// Two scales of the foam atlas separate small floating bubbles from the
// diffuse band of entrained air. Use explicit gradients inside the branch.
float washK = detailK * (1.0-patFade) * saturate(3.0*max(wakeFoam,wakeSlick));
[branch] if (washK > 0.001)
{
    float2 waterXY = p.xy - wd * (0.025 * WindP.z * T);
    float2 st = waterXY / 1.32 + 0.034 * float2(bubbles, cells);
    float3 froth = Texture2DSampleGrad(FoamTex,FoamTexSampler,st,fdx/1.32,fdy/1.32).rgb;
    float flecks = smoothstep(0.18,0.74,0.57*froth.r + 0.30*froth.b + 0.42*lace + 0.45*bubbles);
    float aerated = saturate(0.82*wakeFoam + 0.38*wakeSlick + 0.19*trail);
    WashAir = washK * aerated * (0.68 + 0.32*cells);
    wakeBreak = lerp(wakeBreak, saturate(wakeFoamDrawn*1.32) * (0.10+0.86*flecks), washK);
    trailDrawn *= 1.0 - washK * (0.84 - 0.65*flecks);
}
// Far (the fold table's cover): a pixel's cover there is the share of the sea under foam, not how much of one cap it holds,
// so it is drawn as it is, not to the power 1.5 (a cap's thinning edge): at the lake's 0.2-0.4% that power drew a twentieth
// of it and the caps vanished past about 200 m (docs/far-caps/). The opacity factor fades to its mean, not to the factor
// of the patterns' means (Storm look 1: 0.9 on a crest to 0.55 in its residue; before it, the old cells' 0.6).
float capsDrawnOld = pow(saturate(max(soft * crest > 0.0 ? lerp(crest, soft, 0.5) : 0.0, residue)), lerp(1.5, 1.0, useTable)) * capOpenOld;
float capsDrawn = lerp(capsDrawnOld, pow(saturate(max(softV * crestV > 0.0 ? lerp(crestV, softV, 0.5) : 0.0, residue)), lerp(1.5, 1.0, useTable)) * capOpenNew, FoamLife);
// docs/far-flecks/ (option A of docs/far-caps/): far out the table's cover is the sea's share under foam, a fraction of a
// percent spread evenly over each pixel, which no one can see. Real distant caps are bright flecks on dark water. So the
// cover is redistributed into flecks, never added to: cells five footprints across (the footprint's geometric mean; a
// fleck about three pixels: smaller ones, dimmed by their feather and the temporal AA, didn't read), stepping by twos
// with the footprint and cross-faded between two levels.
// Storm water step 1 (docs/storm-water/far-water/; Bean's playtest: "in the distance the whitecaps start to look like ice
// floating on the water"): the round, world-fixed flecks of one brightness read as floes. Now the cells are laid in the
// wind's frame (across it, along the crests; and downwind) and drift downwind at 2 m/s with the waves, and each holds a
// dash along the crest (half-lengths 0.42 by 0.09 of the cell, edge feathered over at most its half-width: area 0.11875
// (1 + aa^2/12)) with a soft streak downwind of it (an elliptic cone at 0.35, offset 0.16, half-axes 0.28 by 0.16: 0.01422
// more where it shows past the dash), at its own brightness (0.5-1, mean 0.75), for a 4 s life that flares and then fades
// (min(1, 8 age) (1 - age)^1.5: mean 0.3413). Where the long waves are drawn the caps gather on their crests (the fold J
// under 1) and thin in the troughs (1 + clamp(4 (1 - J), -0.9, 0.9): its mean over a wave is 1, as J's is). The
// probability makes the mean the cover. Keep FarCapFleck (WaterTests.cpp) in step: SailingSim.Visual.FarCapFlecks holds
// the mean to the cover.
// docs/far-grain/ (Dec 4 2026; Bean: "the camera high above the boat looking out at the horizon... especially bad if the
// weather is somewhat stormy... the distant waves all have a repeating pattern of foam/whitecaps and so it looks like
// noise/grainy"). Four faults, four changes (FarCaps.x 1; -SailingClassicFarCaps, FarCaps.x 0, draws them as above):
// C1 no saturation: pr_ above was 1 from about 3.4% cover (a storm's 30 kn), every cell holding a dash, then g_ brightened
//    them all: a full lattice of identical dashes. A cell now holds a fleck at most 30% of the time; the cover the flecks
//    can't carry is drawn as plain even cover (farRest), and nothing is brightened. The mean is still the cover.
// C2 melt with distance: a fleck stands for a real cap. Where a cell is bigger than a real cap could fill (12 to 32 m,
//    scaled by FarCaps.w: bigger caps in a blow and at sea), the flecks melt into plain cover: a storm sea reads evenly
//    paler toward the horizon instead of carrying the same 3-pixel dashes to it. Only on views from above (the slope to
//    the pixel 0.01 to 0.03): low views keep their flecks, a real cap standing up off the sea there (and the sprites).
// C3 break the lattice: each fleck its own size (half-length 0.15 to 0.42 of the cell, many small, few large: a squared
//    hash) and place (anywhere it fits across, 0.2 to 0.7 along), and a second layer of cells 1.37 times the size (no
//    common lattice) carrying half the cover. The probability uses the sizes' mean area, so the mean holds.
// C4 groups: past the long waves' fade the caps came evenly; real ones come in sets with empty water between. The cover
//    is multiplied by a mean-1 factor (0.1 to 1.9) of two octaves of value noise in the wind's frame, 6 and 25 peak
//    wavelengths along (FarCaps.y) and half that across, drifting downwind at the group speed (FarCaps.z), weighted in as
//    the mesh's long waves fade.
// Keep FarCapFleckV2 (FarCapTests.cpp) in step: SailingSim.Visual.FarCapFlecks holds the mean to the cover.
float fleck = 0.0;
float farRest = 0.0;
[branch] if (useTable > 0.0 && FarCaps.x > 0.5)
{
    float fS = min(length(fdx), length(fdy)), fL = max(length(fdx), length(fdy));
    float fG = sqrt(fS * fL);
    float kLev = max(log2(max(5.0 * fG, 2.0) / 2.0), 0.0);
    float kF = floor(kLev), kW = kLev - kF;
    float fcov = crest * (1.0 + clamp(4.0 * (1.0 - J), -0.9, 0.9));
    // C4: wave groups (value noise, two octaves, mean 0.5 each; the factor 1 + 0.9 (2 n - 1) has mean 1).
    float gLp = max(FarCaps.y, 4.0);
    float2 gq = float2(dot(p.xy, wd) - FarCaps.z * T, 2.0 * dot(p.xy, wn));
    #define FG_VN(x_) (lerp(lerp(WHASH(fmod(floor(x_), 289.0)), WHASH(fmod(floor(x_) + float2(1.0, 0.0), 289.0)), smoothstep(0.0, 1.0, frac(x_).x)), \
                            lerp(WHASH(fmod(floor(x_) + float2(0.0, 1.0), 289.0)), WHASH(fmod(floor(x_) + float2(1.0, 1.0), 289.0)), smoothstep(0.0, 1.0, frac(x_).x)), smoothstep(0.0, 1.0, frac(x_).y)))
    float gN = 0.65 * FG_VN(gq / (6.0 * gLp) + 17.0) + 0.35 * FG_VN(gq / (25.0 * gLp) + 53.0);
    fcov *= lerp(1.0, 1.0 + 0.9 * (2.0 * gN - 1.0), 1.0 - fade);
    float2 wq = float2(dot(p.xy, wn), dot(p.xy, wd) - 2.0 * T);
    #define FLK_H(c_) WHASH(fmod(c_, 289.0))
    // E[hl^2] for hl = 0.15 + 0.27 u^2 (u uniform): 0.0225 + 0.027 + 0.01458; hw = 0.214 hl; the tail adds 0.3633 x its
    // old 0.01422 (it scales with the dash).
    #define FLK2_MEANHL2 0.06408
    #define FLK2(s_, cov_, out_, rest_) { float2 q_ = wq / (s_); float2 id_ = floor(q_); float2 f_ = q_ - id_; \
        float ep_ = T / 4.0 + FLK_H(id_ + 7.3); float age_ = frac(ep_); float n_ = floor(ep_); \
        float h_ = FLK_H(id_ + float2(n_ * 3.17, n_ * 1.93)); \
        float u_ = FLK_H(id_ + n_ + 4.4); float hl_ = 0.15 + 0.27 * u_ * u_; float hw_ = 0.214 * hl_; \
        float2 c_ = float2(hl_ + (1.0 - 2.0 * hl_) * FLK_H(id_ + n_ + 2.1), 0.2 + 0.5 * FLK_H(id_ + n_ + 5.9)); \
        float aa_ = clamp(fG / ((s_) * hw_), 1e-3, 1.0); float aam_ = clamp(fG / ((s_) * 0.214 * 0.24), 1e-3, 1.0); \
        float ar_ = 3.14159265 * 0.214 * FLK2_MEANHL2 * (1.0 + aam_ * aam_ / 12.0) + 0.005166; \
        float br_ = 0.5 + 0.5 * FLK_H(id_ + n_ + 9.7); \
        float k_ = ar_ * 0.3413 * 0.75; float pr_ = min((cov_) / k_, 0.3); rest_ = max((cov_) - 0.3 * k_, 0.0); \
        float dash_ = saturate((1.0 - length((f_ - c_) / float2(hl_, hw_))) / aa_ + 0.5); \
        float tail_ = 0.35 * saturate(1.0 - length((f_ - c_ - float2(0.0, 0.381 * hl_)) / (float2(0.667, 0.381) * hl_))); \
        float life_ = saturate(8.0 * age_) * pow(1.0 - age_, 1.5); \
        out_ = saturate(step(h_, pr_) * max(dash_, tail_) * life_ * br_); }
    float fl0, fl1, fm0, fm1, rs0, rs1, rm0, rm1;
    FLK2(2.0 * exp2(kF), 0.5 * fcov, fl0, rs0);
    FLK2(4.0 * exp2(kF), 0.5 * fcov, fl1, rs1);
    wq = wq + float2(37.1, 11.3);
    FLK2(2.74 * exp2(kF), 0.5 * fcov, fm0, rm0);
    FLK2(5.48 * exp2(kF), 0.5 * fcov, fm1, rm1);
    fleck = saturate(lerp(fl0, fl1, kW) + lerp(fm0, fm1, kW));
    farRest = lerp(rs0, rs1, kW) + lerp(rm0, rm1, kW);
    // C2: melt into plain cover where a cell outgrows a real cap, on views from above.
    float cellM = 2.0 * exp2(kLev);
    float melt = smoothstep(12.0 * FarCaps.w, 32.0 * FarCaps.w, cellM) * smoothstep(0.01, 0.03, (cam.z - p.z) / max(dist, 1.0));
    fleck *= 1.0 - melt;
    farRest = lerp(farRest, fcov, melt);
    float fcsD = max(dist, 1.0);
    float FCS_W = smoothstep(300.0, 400.0, fcsD) * (1.0 - smoothstep(1100.0, 1250.0, fcsD)) * (1.0 - smoothstep(0.05, 0.14, (cam.z - p.z) / fcsD));
    fleck *= 1.0 - FarCapSprites * FCS_W;
    farRest *= 1.0 - FarCapSprites * FCS_W;
    fleck = saturate(fleck + farRest);
}
else
{
[branch] if (useTable > 0.0)
{
    // (The flecks as they were: -SailingClassicFarCaps.)
    float fS = min(length(fdx), length(fdy)), fL = max(length(fdx), length(fdy));
    float fG = sqrt(fS * fL);
    float kLev = max(log2(max(5.0 * fG, 2.0) / 2.0), 0.0);
    float kF = floor(kLev), kW = kLev - kF;
    float fcov = crest * (1.0 + clamp(4.0 * (1.0 - J), -0.9, 0.9));
    float2 wq = float2(dot(p.xy, wn), dot(p.xy, wd) - 2.0 * T);
    #define FLK_H(c_) WHASH(fmod(c_, 289.0))
    #define FLK(s_, out_) { float2 q_ = wq / (s_); float2 id_ = floor(q_); float2 f_ = q_ - id_; \
        float ep_ = T / 4.0 + FLK_H(id_ + 7.3); float age_ = frac(ep_); float n_ = floor(ep_); \
        float h_ = FLK_H(id_ + float2(n_ * 3.17, n_ * 1.93)); \
        float2 c_ = 0.45 + 0.1 * float2(FLK_H(id_ + n_ + 2.1), FLK_H(id_ + n_ + 5.9)); \
        float aa_ = clamp(fG / ((s_) * 0.09), 1e-3, 1.0); float ar_ = 0.11875 * (1.0 + aa_ * aa_ / 12.0) + 0.01422; \
        float br_ = 0.5 + 0.5 * FLK_H(id_ + n_ + 9.7); \
        float pr_ = saturate(fcov / (ar_ * 0.3413 * 0.75)); float g_ = fcov / max(pr_ * ar_ * 0.3413 * 0.75, 1e-6); \
        float dash_ = saturate((1.0 - length((f_ - c_) / float2(0.42, 0.09))) / aa_ + 0.5); \
        float tail_ = 0.35 * saturate(1.0 - length((f_ - c_ - float2(0.0, 0.16)) / float2(0.28, 0.16))); \
        float life_ = saturate(8.0 * age_) * pow(1.0 - age_, 1.5); \
        out_ = saturate(step(h_, pr_) * max(dash_, tail_) * life_ * br_ * g_); }
    float fl0 = 0.0, fl1 = 0.0;
    FLK(2.0 * exp2(kF), fl0);
    FLK(4.0 * exp2(kF), fl1);
    fleck = lerp(fl0, fl1, kW);
    // docs/far-cap-sprites/: on High and Ultra the upright sprites (M_FarCap) stand in for the flecks where they have the
    // caps' share (low views, 300 m to 1.25 km): the flecks keep the rest, so the two never draw the same cover twice.
    // FCS_W mirrors AWaterSurface::FarCapSpriteWeight.
    float fcsD = max(dist, 1.0);
    float FCS_W = smoothstep(300.0, 400.0, fcsD) * (1.0 - smoothstep(1100.0, 1250.0, fcsD)) * (1.0 - smoothstep(0.05, 0.14, (cam.z - p.z) / fcsD));
    fleck *= 1.0 - FarCapSprites * FCS_W;
}
}
capsDrawn = lerp(capsDrawn, max(fleck, residue), useTable);
float capsOnly = capsDrawn;   // docs/blow-sea/: the whitecaps without the boats' trails, for the storm water look's foam
FoamTone = lerp(FoamTone, lerp(0.5, lerp(0.75, 0.5, trailAge), FoamLife), saturate(trailDrawn / max(capsDrawn + trailDrawn, 1e-3)));
capsDrawn = max(capsDrawn, trailDrawn);
// docs/spray/: the white water the player's boat makes, from the hull clip map in her frame (FHullClipMap, as V4_WPO's
// clip): foam clinging along her waterline where the water meets the skin (the bottom just above the drawn surface,
// inside the deck plan), and the churned water behind a transom (past the hull's end aft, within its beam, fading over a
// few metres that grow with her speed). Both grow with her speed from 0.8 m/s and are broken by WB_NOISE's bubbles.
float hullFoam = 0.0;
float hullNear = 0.0;   // realism audit 9 (docs/water-at-hull/): how close to her side, for the contact darkening below
float2 hfr = p.xy - HullClipA.xy;
float hfReach = length(HullClipRect.zw) + 3.0 + 1.5 * HullClipV.z;   // the churn runs past the map aft
[branch] if (HullClipA.w > 0.0 && HullClipV.w > 0.0 && dot(hfr, hfr) < hfReach * hfReach)
{
    float3 hq = float3(p.xy, LongN.w) - HullClipA.xyz;
    float hbx = dot(hq, HullClipB.xyz), hby = dot(hq, HullClipC.xyz), hbz = dot(hq, HullClipD.xyz);
    float4 hc = HullClipMap.SampleLevel(HullClipMapSampler, (float2(hbx, hby) - HullClipRect.xy) / HullClipRect.zw, 0);
    float spd = saturate((HullClipV.z - 0.8) / 3.0);
    float2 hn1 = float2(hbx * 2.7 + T * 0.9 * HullClipV.z, hby * 4.1);
    float2 hn2 = float2(hbx * 7.3 + T * 1.3 * HullClipV.z, hby * 8.9 + 3.7);
    float hn = saturate(WB_NOISE(hn1) * 0.65 + WB_NOISE(hn2) * 0.55 - 0.1);
    // Outside the map the clamped texel's margins stop at its two texels of padding (a few cm): count the rest of the way
    // too, or the waterline band and the churn ran on sideways to the branch's reach, a flat white polygon off her low
    // side (docs/clipping-audit-2/water-rectangle.jpg).
    float2 hout = max(HullClipRect.xy - float2(hbx, hby), 0.0) + max(float2(hbx, hby) - HullClipRect.xy - HullClipRect.zw, 0.0);
    float side = hc.b - hout.y;
    float gap = hc.r - hbz;
    float wl = saturate(1.0 - gap / (0.03 + 0.07 * spd)) * step(0.0, gap) * saturate(min(side, hc.a - hout.x) / 0.1 + 1.0);
    // Past the map's aft edge the clamped texel stops counting: add the rest of the way (docs/sails-1/: the churn
    // ended in a hard line there and ran straight aft at the transom's width, a white rectangle). It spreads and softens
    // as it goes, and fades out well inside the branch's reach.
    float aft = -hc.a + max(HullClipRect.x - hbx, 0.0);
    float spread = side + 0.3 * aft;
    float churn = saturate(spread / (0.15 + 0.3 * aft)) * step(0.0, aft) * step(hbx, HullClipRect.x + 0.5 * HullClipRect.z)
        * exp(-aft / (0.4 + 0.45 * HullClipV.z)) * saturate(1.0 - aft / (2.5 + 1.2 * HullClipV.z));
    hullFoam = spd * max(wl * (0.45 + 0.55 * hn), churn * saturate(hn * 1.7 - 0.25));
""" + HULL_WASH + """
    // Realism audit 9: the water against her side sees her topsides where it would see the sky (its reflection and its
    // skylight half blocked) and lies in her shade: a dark band along the waterline, full under the flare (inside the
    // deck plan) and fading over HULL_NEAR_M outside it, along her length only (not ahead of the bow or in the churn
    // astern). From the same clip map as the waterline foam, so it follows the heel and the trim.
    float outM = max(-side, 0.0);
    hullNear = exp(-outM / HULL_NEAR_M) * step(0.0, -hout.x) * step(hbx, HullClipRect.x + HullClipRect.z) * step(0.0, hc.a - hout.x + 0.05);
}
FoamTone = lerp(FoamTone, 1.0, saturate(hullFoam * 2.0) * (1.0 - saturate(caps * 4.0)));
// Storm look 3: the rain's splashes (above), while a pixel still resolves them (a speck is about 2 cm: gone into the
// rain's general greying, 0.10 Rain, by a 5 cm footprint).
float splashSeen = RainHits.x > 0.0 ? 0.8 * rainSplash * (1.0 - saturate(caps * 4.0)) : 0.8 * rainSplash * (1.0 - smoothstep(0.02, 0.05, footMip));
FoamTone = lerp(FoamTone, 1.0, saturate(splashSeen * 2.0) * (1.0 - saturate(caps * 4.0)));
""" + shore_wash.WATER_TONE + """// docs/far-wake/: the lanes' white, bubbly near (the boats' wash noise) and its mean cover far off, where the noise would shimmer.
float laneFoam = laneWhite * lerp(saturate(bubbles * 2.2), 0.55, smoothstep(40.0, 120.0, dist));
FoamTone = lerp(FoamTone, 0.9, saturate(laneFoam * 2.0) * (1.0 - saturate(caps * 4.0)));
WashAir = max(WashAir,shoreAir);
Foam = saturate(max(capsDrawn * (1.0 - shoreDamping) + wakeBreak + hullFoam + laneFoam, 0.85 * lap) + rainFar + splashSeen);
Dark = saturate((gustRatio - 0.95) * 2.5);
Dark = max(Dark, HULL_NEAR_DARK * hullNear);
// Glassy calm: W2: where the local wind falls under about 3 m/s the capillaries die, and under 1.5 m/s the water is a
// mirror (a lull on a light day, the lake at dawn); a puff ruffles it again within seconds (the map's roughness rises in
// about 2 s and settles over 10). Was under about 2 kn only.
float glass = (1.0 - smoothstep(1.5, 3.0, rough * 8.0)) * (1.0 - Dark);
// W2: slicks: in light air (the slow wind under about 6 m/s) bands of smooth water lie along the wind where surface films
// gather: tens of metres across, hundreds long, wandering. They follow the wind's direction over minutes (WindSlow).
// docs/lake-streaks/ (Bean, Nov 25: white streaks passing across the lake, too regular, stuttering): slicks and windrows
// were laid along one direction measured from the map origin (the club), so each small turn of the slow wind swung the
// whole pattern about the club, rows a kilometre out sliding sideways metres at a time in 10 Hz steps. Now they lie in two
// fixed frames, WindSlow.xy (the older direction) and WindSlow.zw (the newer), and cross-fade between them
// (WindRowFade.x, 0 older .. 1 newer, over most of a minute) when the wind turns: nothing slides across the water.
// WindRowFade.y is the surface drift (m along the wind, on the render clock) that carries the windrows' dashes downwind.
// The footprint fades use the position derivatives taken above (fdx, fdy): no gradients inside the branch.
#define SLK_H(c) WHASH(fmod(c, 289.0))
#define SLK_VN(q_) lerp(lerp(SLK_H(floor(q_)), SLK_H(floor(q_) + float2(1, 0)), smoothstep(0.0, 1.0, frac(q_).x)), lerp(SLK_H(floor(q_) + float2(0, 1)), SLK_H(floor(q_) + float2(1, 1)), smoothstep(0.0, 1.0, frac(q_).x)), smoothstep(0.0, 1.0, frac(q_).y))
float slick = 0.0, wrow = 0.0;
[unroll] for (int fr = 0; fr < 2; ++fr)
{
    float frW = fr == 0 ? 1.0 - WindRowFade.x : WindRowFade.x;
    [branch] if (frW > 0.001)
    {
        float2 sw = normalize((fr == 0 ? WindSlow.xy : WindSlow.zw) + float2(1e-4, 0.0));
        float2 sn = float2(-sw.y, sw.x);
        float across = dot(p.xy, sn), along = dot(p.xy, sw);
        float fwA = abs(dot(fdx, sn)) + abs(dot(fdy, sn));   // fwidth(across), m per pixel
        // W2 follow-up (Mac gate still, 7 kn from 300 m; PC pre-screen): slicks as they look from the air: long filaments
        // along the wind that meander, part and rejoin, a few to tens of metres across, a hundred or more apart, patchy.
        // Bands cut from a lattice read as ruled lines in perspective however they are hashed, so: the ridge of a value
        // noise stretched along the wind (900 m along, 160 m across), its domain warped by a coarser one so the filaments
        // bend; the ridge's threshold wanders (wider and thinner filaments) and a third, slower noise leaves about half the
        // water without any. Faded out where a filament would be under a few pixels.
        float2 sq0 = float2(along / 900.0, across / 160.0);
        float2 sw1 = sq0 * float2(0.6, 0.45) + 11.3, sw2 = sq0 * float2(0.5, 0.4) + 3.7;
        float2 sq = sq0 + float2(0.35, 0.9) * (float2(SLK_VN(sw1), SLK_VN(sw2)) - 0.5);
        float2 sq2 = sq * float2(2.1, 1.9) + 5.1, sq3 = sq * 0.7 + 21.0, sq4 = sq * float2(0.25, 0.3) + 7.9;
        float sN = 0.65 * SLK_VN(sq) + 0.35 * SLK_VN(sq2);
        float ridge = 1.0 - abs(2.0 * sN - 1.0);
        float sEdge = lerp(0.8, 0.93, SLK_VN(sq3));
        float band = smoothstep(sEdge, sEdge + 0.05, ridge) * smoothstep(0.38, 0.62, SLK_VN(sq4));
        slick += frW * band * (1.0 - smoothstep(3.5, 6.0, slowMs)) * (1.0 - glass) * saturate(1.0 - fwA / 160.0 * 10.0);
        // W2: windrows (Langmuir circulation) from about 3 m/s: thin lines of foam and smoother water along the wind, a
        // few to 20 m apart. docs/lake-streaks/: the rows were sines (a fixed 14 m spacing, sine bends and sine dashes,
        // three rows in four on), and their smoothed water mirrors the sky, so the lake carried a ruled field of white
        // lines. Now the spacing (about 14 m) bends by value noise, under half the rows exist and each only in stretches
        // a hundred or two metres long, the dashes are value noise, and they fade out by 150 m.
        float alongR = along - WindRowFade.y;
        float2 wv = float2(alongR / 260.0, across / 120.0);
        float wx = across / 14.0 + 0.9 * (SLK_VN(wv + 31.7) - 0.5) + 0.45 * (SLK_VN(wv * 3.1 + 17.3) - 0.5);
        float wk = floor(wx);
        float wh = SLK_H(float2(wk, 3.7)), wh2 = SLK_H(float2(wk, 11.9));
        float wOn = step(0.55, wh) * smoothstep(0.5, 0.75, SLK_VN(float2(alongR / lerp(120.0, 260.0, wh2), wk * 0.61 + 5.3)));
        float wdash = SLK_VN(float2(alongR / lerp(3.5, 7.0, wh), wk * 1.37 + 0.9));
        float ww = lerp(0.6, 1.8, wh2);   // each row its own width
        float wline = (1.0 - smoothstep(0.008 * ww, 0.025 * ww, abs(frac(wx) - (0.35 + 0.3 * wh)))) * smoothstep(0.4, 0.75, wdash) * wOn * lerp(0.4, 1.0, wh2);
        wrow += frW * wline * smoothstep(3.0, 4.5, slowMs) * saturate(1.0 - dist / 150.0) * saturate(1.0 - fwA / 14.0 * 8.0);
    }
}
wrow *= 1.0 - WindRowFade.z;   // -SailingNoWindrows
// The gale streaks below (24 kn and up) keep one frame turning with the wind: between the two, on the render clock.
float2 sw = normalize(lerp(WindSlow.xy, WindSlow.zw, WindRowFade.x) + float2(1e-4, 0.0));
float2 sn = float2(-sw.y, sw.x);
float across = dot(p.xy, sn), along = dot(p.xy, sw);
// docs/wake-slick/: a boat's wake lane (FWakeGrid's slick: the water she stirred behind her), the wind's ripples damped
// along it. sailing-feedback #9: it was 0.8 * saturate(1.5 slick), flat at full strength for most of its length, and drew
// a long dark ribbon with hard edges; now it follows the lane (0.45 at most against 0.8, softer as it thins), a
// faint smoother track that fades out a few lengths astern.
float smoothing = max(max(glass, 0.45 * saturate(wakeSlick) * sqrt(saturate(wakeSlick))), max(0.65 * slick, 0.3 * wrow)); // windrows 0.5 -> 0.3: a faint line, not a mirror (docs/lake-streaks/)
sx *= 1.0 - 0.85 * smoothing; sy *= 1.0 - 0.85 * smoothing;
slopeVar *= 1.0 - 0.92 * smoothing;
// docs/rain-hits/: the rain's rings and pocks go on after the smoothing (a glassy calm shows them best), and the rings no
// pixel resolves roughen it.
sx += rhS.x; sy += rhS.y;
slopeVar += rhVar;
[branch] if (patFade < 1.0 && 0.05 * wrow > FOAM_SEEN && !patDone) FOAM_PAT(); // docs/storm-water/foam-cost/: a windrow is foam too
Foam = saturate(Foam + 0.05 * wrow * lace); // a faint, lacy line of bubbles and scum; mostly they read as smoother water
// Storm water step 6 (docs/storm-water/gale-streaks/): in a gale the wind blows the breakers' foam into streaks along it,
// over the whole sea (WMO: force 7 "foam ... begins to be blown in streaks", 8 "well-marked streaks", 9 "dense streaks").
// Two sets of soft bands along the slow wind (rows about 6 and 2.2 m apart, each row its own place and width, 8-22 % of
// its spacing, the width wandering along it), meandering, broken into dashes some 35 and 15 m long and ragged by the foam
// texture's strings, drifting downwind at 3 % of the wind. They fade in
// from 24 to 32 kn of the sea's mean wind (none on a 20 kn day) and fill in (more rows drawn) toward 40 kn. Far out a line
// narrower than the footprint across it is drawn as its mean cover, so the streaks become a faint whitening, never a
// moire. Aged foam's tone (0.6), mottled by the foam texture's marbling. Not in the caps' mask: the cover tests and -SailingDebugFoam don't see them.
float galeW = smoothstep(24.0, 32.0, meanKn);
float galeFx = fwidth(across);
[branch] if (galeW > 0.0)
{
    float galeDens = lerp(0.35, 0.85, smoothstep(30.0, 40.0, meanKn));
    """ + GALE_O2_DENS + """
    float galeAlong = along - 0.03 * slowMs * T;
    float galeS = 0.0;
    #define GALE_ROW(S_, L_, k_, out_) {         float x_ = across / (S_) + 1.6 * (SLK_VN(float2(galeAlong / ((L_) * 1.5), across / ((S_) * 5.0)) + 4.1 * (k_)) - 0.5)             + 0.5 * (SLK_VN(float2(galeAlong / ((L_) * 0.4), across / (S_) * 0.7) + 2.3 * (k_) + 8.0) - 0.5);         float id_ = floor(x_); float h_ = SLK_H(float2(id_, 7.1 * (k_) + 1.3));         float c_ = 0.5 + 0.3 * (frac(h_ * 31.7) - 0.5);         float w_ = lerp(0.08, 0.22, frac(h_ * 13.7)) * lerp(0.35, 1.25, SLK_VN(float2(galeAlong / 7.0 + id_ * 5.1, id_ + 3.0 * (k_))));         float aa_ = max(galeFx / (S_), 1e-4);         float prof_ = saturate(1.0 - abs(frac(x_) - c_) / (0.5 * w_ + aa_));         float ln_ = lerp(prof_ * prof_ * (3.0 - 2.0 * prof_), 0.5 * w_, saturate(aa_ / w_ - 0.5));         float seg_ = smoothstep(0.42, 0.72, SLK_VN(float2(galeAlong / (L_) + id_ * 3.7, id_ * 1.3 + 9.0 * (k_))));         out_ = ln_ * seg_ * step(h_, galeDens); }
    float g1 = 0.0, g2 = 0.0;
    GALE_ROW(6.0, 35.0, 0.0, g1);
    GALE_ROW(2.2, 15.0, 1.0, g2);
    // Ragged and stringy, not ruled: broken up by the foam texture's streaks (drawn along the wind) and mottled by its
    // marbling.
    galeS = max(g1, 0.7 * g2) * galeW * lerp(0.25, 1.0, smoothstep(0.03, 0.35, foamStreak)) * lerp(0.55, 1.0, smoothstep(0.1, 0.6, cells));
    """ + GALE_O2_WHITEN + """    float galeDrawn = 0.7 * galeS;
    FoamTone = lerp(FoamTone, 0.6, saturate((galeDrawn - Foam) / max(galeDrawn, 1e-3)));
    Foam = max(Foam, galeDrawn);
}
""" + FOAM_MEMORY_DRAW + """// Storm look 1: fresh foam stands a centimetre or two proud of the water, a heap of bubbles (aged lace lies flat in its
// films), so the light catches it: a height from the drawn foam, its freshness (FoamTone) and its marbling, its slope
// from the screen derivatives solved for the surface through the pixel's footprint (fdx, fdy: the 2x2 inverse), faded
// with the pattern and capped at a slope of 0.4. The foam and the water share one normal (single layer water). Taken here,
// outside every branch, so the derivatives are defined; STORM_FOAM_BUMP 0 turns it off.
{
    float fH = FoamLife * STORM_FOAM_BUMP * 0.02 * Foam * saturate(2.0 * FoamTone - 0.8) * lerp(0.5, 1.0, cellsE) * (1.0 - patFade);
    float2 hd = float2(ddx(fH), ddy(fH));
    float det = fdx.x * fdy.y - fdx.y * fdy.x;
    float2 fGrad = abs(det) > 1e-12 ? float2(fdy.y * hd.x - fdx.y * hd.y, fdx.x * hd.y - fdy.x * hd.x) / det : float2(0.0, 0.0);
    fGrad *= min(1.0, 0.4 / max(length(fGrad), 1e-5));
    sx += fGrad.x; sy += fGrad.y;
}
// Glint: a calm morning's sharp sun path, broadening with the wind and the ripples it raises; rain flattens and greys.
float r0 = lerp(lerp(0.015, 0.22, saturate((rough - 0.3) * 0.7)), 0.004, smoothing);
// GGX alpha = roughness^2; the unresolved slope variance adds to it (scaled down: the engine's GGX has no multiple
// scattering, so a fully rough grazing reflection comes out darker than the sky sheen real water shows).
float alpha = sqrt(r0 * r0 * r0 * r0 + 0.3 * slopeVar);
// Graphics G6: never smoother than the wind allows. Cox and Munk's mean square slope (0.003 + 0.00512 U, U in m/s at 10 m)
// is mostly in waves shorter than any texel here: unresolved, it is roughness. Without it a 16 kn bay mirrored the boats
// like a calm (round 7's race start) and the far lake from the drone read as a glossy sheet. A little over half of it
// (the resolved slopes carry the rest), none on glassy water.
float cm = 0.003 + 0.00512 * rough * 8.0;
// docs/near-water/: where the capillary wavelets are drawn (to 2 cm) the unresolved share is what is shorter still. In the
// saturation range (slope variance flat in log k) down to the capillary end near 0.5 cm, waves under 2 cm hold
// ln(2 / 0.5) / ln(10 / 0.5) = 46% of what waves under 10 cm do: the floor's alpha times sqrt(0.46) = 0.68 there.
alpha = max(alpha, sqrt(2.0 * cm) * 0.55 * (1.0 - smoothing) * (1.0 - 0.4 * Glitter) * lerp(1.0, 0.68, capW));
// Graphics G8 cinematic look (AWaterSurface: Glitter, High and Ultra): a sharper lobe toward the sun, so the glitter
// path breaks into the dense sparkle of a sunset photo instead of a soft sheen. Only the unresolved floor is cut: the
// resolved slopes and their mip variance (LEAN) still set its width.
// W2: polarized sunglasses (AWaterSurface: -SailingPolarized, sailing.Polarized): they cut the sky's glare most near
// Brewster's angle (53 degrees from the vertical), so the water's own texture (puffs, lulls, slicks) stands out.
float3 vdir = normalize(cam - p);
float inc = acos(saturate(vdir.z));
Spec = 0.5 * (1.0 - 0.8 * Polarized * exp(-pow((inc - 0.93) / 0.42, 2.0)));
Spec *= 1.0 - HULL_NEAR_SPEC * hullNear;
// Storm water step 1: seen at a grazing angle the sea reflects most of the sky, so foam stands out less against it: the
// foam's opacity falls with Schlick's Fresnel for the flat sea at this view (to 45% at the horizon), and the haze then
// lies over both alike. Up close and from above nothing changes.
// Storm water look (below): the foam's boosts give way where M_FarCap's sprites take the caps (High, Ultra), as the flecks
// do (FCS_W), so the crossfade shows no step; the sprites lift their own white alike.
float swFd = max(dist, 1.0);
float swF = StormWater.x * (1.0 - FarCapSprites * smoothstep(300.0, 400.0, swFd) * (1.0 - smoothstep(1100.0, 1250.0, swFd)) * (1.0 - smoothstep(0.05, 0.14, (cam.z - p.z) / swFd)));
Foam *= 1.0 - 0.55 * (1.0 - 0.5 * swF) * pow(1.0 - saturate(vdir.z), 5.0);
OceanShare = om;
// The Straits use depth for water colour independently of the swell exposure.
// Tile 6 green is zero in other worlds, 1 + the bank weight on clear-water maps.
[branch] if (SeaP.w > 0.0 && seaShortBank.g >= 0.99)
{
    float bankWeight = saturate(seaShortBank.g - 1.0);
    float nearWeight = saturate(ShoreRect.w) * smoothstep(0.0, 0.23, shoreEdge);
    float localBank = 1.0 - smoothstep(0.0, 13.0, sd);
    OceanShare = 1.0 - lerp(bankWeight, localBank, nearWeight);
    // Tile 6 blue is potential reef cover. Break up the coarse cells in map space.
    float reef = seaShortBank.b * smoothstep(0.06, 0.38, vdir.z) * (1.0 - smoothstep(650.0, 1600.0, dist));
    reef *= lerp(1.0, smoothstep(1.6, 3.0, sd) * (1.0 - smoothstep(6.0, 10.0, sd)), nearWeight);
    [branch] if (reef > 0.01)
    {
        float2 uvReef = float2(dot(p.xy, float2(0.89,0.46)), dot(p.xy, float2(-0.46,0.89)));
        float2 coarse = uvReef / float2(42.0, 23.0);
        float flecks = WB_NOISE(coarse) * 0.50 + WB_NOISE(uvReef / 10.0) * 0.30 + WB_NOISE(uvReef / 3.0) * 0.20;
        float coral = smoothstep(0.47, 0.69, flecks) * saturate(reef * 1.35);
        Dark += coral * 1.55;
        OceanShare = lerp(OceanShare, 0.78, coral * 0.45);
    }
}
// Storm water look (docs/blow-sea/): in a blow the whitecaps stand out from the dark sea (#27: "small and grey"): their
// aged lace keeps more of its white (residue 0.5 -> 0.7 at full strength), thin lace is a little more opaque, less of it
// is lost to the sky's glare at grazing (above). Only the caps' share of the foam (not the rain's veil, windrows, gale
// streaks or the boats' white water); the cover, the cap mask and -SailingDebugFoam are unchanged. The water body
// lightens on the crests, where the light comes through thin water (to 1 + 0.35 STORM_CREST_LIFT of the albedo at half the
// long waves' significant height up: StormWater.y, AWaterSurface::LongSignificantHeightAt) and darkens in the troughs (1 - 0.35 STORM_TROUGH_DARK): the contrast between crest and trough a
// storm sea shows. The height is the long waves' alone (LongH: faded out with the mesh, so far water is as before; the
// chop, the wakes and the FFT ocean's swell don't count), and the dark band along a hull (hullNear) is kept.
{
    float sW = StormWater.x;
    float capShare = saturate(capsOnly / max(Foam, 1e-3)) * swF;
    FoamTone = lerp(FoamTone, 1.0 - 0.6 * (1.0 - FoamTone), capShare);
    Foam = saturate(Foam + STORM_FOAM_OPACITY * swF * min(capsOnly, Foam));
    float hN = LongH / max(StormWater.y, 0.1);
    float crestUp = smoothstep(0.0, 0.5, hN), trough = 1.0 - smoothstep(-0.5, 0.0, hN);
    Dark += sW * (STORM_TROUGH_DARK * trough - STORM_CREST_LIFT * crestUp * (1.0 - Foam) * (1.0 - saturate(hullNear)));
    Dark = max(Dark, -2.0);   // albedo at most 1.7 times, whatever the knobs
}
Rough = sqrt(alpha) + 0.08 * saturate((gustRatio - 1.0) * 3.0) + Rain * 0.12;
// docs/water-facets: within 30 m of the camera Lumen traced the near-mirror water's reflection into its surface cache, and the detail
// normals broke it into khaki and dark pixel-stepped patches (Hobie stern, Nov 30 2026). A roughness floor there (fading out by 80 m)
// stops the mirror-like trace; not on glassy water (glass: a calm's clean mirror has no detail normals to break it), nor far out.
// Keep the reflection guard where a pixel covers many ripples. Resolved
// facets can reflect the sky more clearly, particularly in the wake slick.
float rGuard = 0.6;
[branch] if (detailK > 0.0)
{
    float spreadK = smoothstep(0.18,1.06,rough);
    float guard = lerp(0.29,0.46,spreadK) + 0.11*smoothstep(0.007,0.032,slopeVar);
    rGuard = lerp(rGuard,guard,detailK);
    float relief = detailK * (1.0-glass) * (1.0-saturate(Foam+WashAir));
    sx += 0.19*relief*LongN.x;
    sy += 0.19*relief*LongN.y;
    Dark += relief * clamp(-1.9*LongN.w / max(StormWater.y,0.19),-0.58,0.70);
}
Rough = max(Rough, rGuard * (1.0 - glass) * (1.0 - smoothstep(30.0, 80.0, length(p.xy - cam.xy))));
// Shelter the capillary slopes beside solid structures, preserving wakes.
float shelter = dockK * (1.0 - saturate(2.0 * (wakeFoam + hullFoam))) * (1.0 - Rain);
sx *= 1.0 - 0.54 * shelter;
sy *= 1.0 - 0.54 * shelter;
Rough = lerp(Rough, max(0.035, 0.55 * Rough), shelter);
Dark += min(max(2.85 - Dark,0.0), 0.98 * shelter + 0.29 * rockK);
Spec *= (1.0 - 0.23 * shelter) * (1.0 - 0.25 * BedClear);
// W8: -SailingDebugFoam: the whitecaps alone, for counting on a screenshot (docs/water-8/whitecaps). A pixel is foam with
// the probability of its whitecap cover (a fixed hash of the pixel, so the temporal AA keeps it binary); the water is
// black (no reflection, albedo cut through Dark), flat.
[branch] if (DebugFoam > 0.0 || RainLineB.w > 0.5)
{
    float hsh = WHASH(floor(Parameters.SvPosition.xy));
    // 1: the whitecaps (crests and their residue); 2: the crests alone; 3: where the fold is under the threshold.
    Foam = DebugFoam > 3.5 ? persist : (DebugFoam > 2.5 ? step(Jt, capThr) : step(hsh + 1e-4, DebugFoam > 1.5 ? crest : caps));   // 4: the W4 foam grid
    // Probe the actual local amount or the mist before whitecaps saturate the result.
    if (RainLineB.w > 0.5) Foam = lerp(Rain, saturate(rainMist / 0.22), step(1.5, RainLineB.w));
    FoamTone = 1.0;
    Spec = 0.0;
    Dark = 1.0 / 0.35;
    Rough = 1.0;
    BodyT = 1.0;
    return float3(0.0, 0.0, 1.0);
}
// docs/far-water-speckle/: never a mirror direction below the horizon. Far out, at a grazing view, a short wave's slope
// turned a pixel's reflection down into the water; Lumen's ray met the dark lake or shore there and the far water was
// peppered with dark pixels. Where it would, the mirror direction is lifted to just above the horizon in the same
// vertical plane and the normal is the half-vector to it (exact, and only on those pixels: glints toward a sun above
// the horizon and the far caps' foam are untouched).
float3 nOut = normalize(float3(-sx, -sy, 1.0));
float3 rOut = 2.0 * dot(nOut, vdir) * nOut - vdir;
[branch] if (rOut.z < 0.02)
{
    float2 rh = rOut.xy / max(length(rOut.xy), 1e-5);
    float3 rUp = float3(rh * 0.9998, 0.02);
    nOut = normalize(vdir + rUp);
}
// docs/lake-body/: the light the water body sends up leaves through the surface, which passes 1 - F of it: at a grazing look
// only about a quarter of what leaves straight up (Fresnel for water, n 1.333). The single layer water pass drew the body's
// light the same at every angle (2-6 deg below the horizon it was 1.3 times its straight-down value, against 0.2-0.5), so the
// far water carried a strong olive veil. Each pixel's own facet (nOut), so rippled water averages its facets'
// transmission; relative to the straight-down transmission, so the body seen from above is unchanged.
{
    float c = saturate(dot(nOut, vdir));
    float st = sqrt(saturate(1.0 - c * c)) / 1.333;
    float ct = sqrt(saturate(1.0 - st * st));
    float rs = (c - 1.333 * ct) / max(c + 1.333 * ct, 1e-5);
    float rp = (1.333 * c - ct) / max(1.333 * c + ct, 1e-5);
    BodyT = saturate((1.0 - 0.5 * (rs * rs + rp * rp)) / 0.98);
}
return nOut;
"""


def foam_texture():
    """T_FoamLace (scripts/import_foam_texture.py), or the linear default until it is imported."""
    path = "/Game/Materials/Foam/T_FoamLace"
    return unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else linear_default()


SUN_GLOW_CODE = """
// docs/sun-glow/: sunlight through the thin tops of the waves, toward the eye (V points at the camera, L at the sun).
float3 p = P * 0.01;
float3 V = normalize(Cam * 0.01 - p);
float3 glow = float3(0.0, 0.0, 0.0);
[branch] if (SunGlow.x > 0.0 && L.z > -0.02)
{
    // The forward lobe (g 0.5): 0.48 looking straight at the sun, 0.2 at 37 deg off it, 0.06 at 90.
    float mu = dot(-V, L);
    float hg = 0.75 / (12.566 * pow(max(1.25 - mu, 1e-3), 1.5));
    // On the crests: the drawn height (long waves, chop, wakes, swell: LongN.w) over the sea's significant height.
    float crest = smoothstep(0.0, 0.7, LongN.w / max(SunGlow.y, 0.1));
    // Thin water: a face tilted up toward the eye; a low sun goes through the crest, a high one mostly down into the body.
    float steep = saturate((1.0 - N.z) * 6.0);
    float lowSun = lerp(1.0, 0.3, smoothstep(0.35, 0.85, L.z));
    // A metre of the body: its single scattering (albedo) after its extinction; the lake's silt eats it, the sea's is teal.
    float3 col = Albedo.rgb * exp(-Ext.rgb);
    glow = E * col * (hg * crest * (0.35 + 0.65 * steep) * lowSun * (1.0 - Foam) * BodyT * SunGlow.x);
}
// docs/gpu-water/ part 3 (hull flow): the bubbles under her wake (Bubble: the wake grids', 0..1) light up the water just
// below the surface: air pushed under at the bow wave's crest and churned astern scatters the light back up before the
// body can absorb it, so the bubbly water shows as a pale patch of the body's own colour (turquoise offshore, a paler khaki
// on the silty lake), brighter seen into the sun (bubbles scatter forward). Half a metre of the body's extinction (they
// lie shallow), the sky's light (a quarter of the sun's, the same everywhere) plus the sun's forward lobe; never through
// foam (the foam is drawn over it). SunGlow.z is the strength (0 without hull flow; -SailingWakeBubbles=<f>).
[branch] if (SunGlow.z > 0.0 && Bubble > 0.001)
{
    float mub = dot(-V, L);
    float hgb = 0.75 / (12.566 * pow(max(1.25 - mub, 1e-3), 1.5));
    float3 colb = sqrt(max(Albedo.rgb, 0.0)) * exp(-0.5 * Ext.rgb);
    glow += E * colb * (Bubble * (1.0 - Foam) * (0.25 * 0.318 + 0.5 * hgb * saturate(L.z * 4.0 + 0.1)) * BodyT * 0.35 * SunGlow.z);
}
// SunGlow.w transfers the body's scattering away from the raw directional
// shadow. Approximate one diffuse hemisphere with the cloud-dimmed sun's
// illuminance and the local water colour. No light through opaque foam.
[branch] if (SunGlow.w > 0.0)
{
    glow += E * saturate(BodyColor.rgb) * (0.06 * SunGlow.w * (1.0 - Foam));
}
return glow;
"""


def foam_memory_inputs(mat, shade, tex):
    """docs/foam-memory/: the foam memory layer's texture (FoamMemory), its rect and switches (FoamMemoryP) into the shade."""
    connect(tex("FoamMemory", 3250), "", shade, "FoamMemory")
    connect(vector(mat, "FoamMemoryRect", (0, 0, 256, 0), -2200, 1500), "RGBA", shade, "FoamMemoryRect")
    connect(vector(mat, "FoamMemoryP", (1, 1, 0, 0), -2200, 1600), "RGBA", shade, "FoamMemoryP")


def bubble_glow(mat, albedo, extinction, shade):
    """docs/foam-memory/ (O4): the body's albedo, paler and turquoise where the water has just broken (BUBBLE_GLOW_CODE)."""
    glow = custom(mat, BUBBLE_GLOW_CODE, ["Albedo", "Ext", "Bubble"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -200, 800)
    connect(albedo, "", glow, "Albedo")
    connect(extinction, "", glow, "Ext")
    connect(shade, "Bubble", glow, "Bubble")
    return glow


def build_water_v4():
    """M_WaterV4 (Visual V4, Medium and High): the physics' long waves drawn exactly with Gerstner choppiness, the short
    waves from the FFT of the same spectrum, whitecaps from folding crests, the boats' own waves (iWave), rain rings,
    and Single Layer Water: light absorbed and scattered by the water body itself (olive-brown and murky on the lake,
    grey-green on the bay, blue-green offshore), the bottom showing through in the shallows, the hull refracted below."""
    mat = new_material("M_WaterV4")
    pos = node(mat, unreal.MaterialExpressionWorldPosition, -1800, 0,
               world_position_shader_offset=unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
    cam = node(mat, unreal.MaterialExpressionCameraPositionWS, -1800, 100)
    time = scalar(mat, "WaveTime", 0.0, -1800, 200)
    fade = scalar(mat, "WaveFadeMeters", 900.0, -1800, 300)
    chop = scalar(mat, "Choppiness", 1.5, -1800, 460)
    thr = scalar(mat, "FoamThreshold", 0.6, -1800, 540)
    waves = [vector(mat, f"Wave{i:02d}", (0, 0, 0, 0), -1600, -2000 + i * 60) for i in range(NUM_WAVES)]
    amps = [vector(mat, f"WaveAmp{i:02d}", (0, 0, 0, 0), -1400, -2000 + i * 60) for i in range(NUM_WAVES // 4)]
    linear = linear_default()
    def tex(name, y):
        return node(mat, unreal.MaterialExpressionTextureObjectParameter, -1800, y, parameter_name=name, texture=linear,
                    sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    tx = {n: tex(n, 1300 + 150 * i) for i, n in enumerate(("OceanA", "OceanB", "OceanMask", "DetailA", "DetailB", "RippleB", "WakeGrid", "ShoreMap", "DetailC", "FoamGrid", "CapillaryB", "DetailD", "DetailE", "WakeGridPrev"))}
    ocean_p = vector(mat, "OceanParams", (480, 60, 0, 6000), -1800, 2400)
    ocean_rect = vector(mat, "OceanMaskRect", (0, 0, 1, 1), -1800, 2500)
    # x: chop tile (m), y: ripple tile (m), z: distance the short waves fade over (m), w: 1 = ripples on (High).
    detail_p = vector(mat, "DetailParams", (23, 3.1, 300, 0), -1800, 2600)
    # docs/near-water/: x: capillary tile (m), y, z: drawn in full to, faded out by (m), w: 1 = on (High and Ultra).
    capillary_p = vector(mat, "CapillaryP", (0.64, 12, 24, 0), -2000, 2600)
    # docs/chop-cascades/: the long chop's tile (m), its turn's cos and sin, w = 1 when on (AWaterSurface::DrawnLongChop).
    detail_q = vector(mat, "DetailQ", (61.7, 0.7986, 0.6018, 0), -2000, 2700)
    wake_rect = vector(mat, "WakeGridRect", (0, 0, 25.6, 128), -1800, 2700)
    # docs/wake-blend/: the older of the two wake steps drawn (WakeGridPrev's rect) and the blend toward the newer
    # (AWaterSurface::ApplyWakeBlend; 1 = the newest alone, -SailingClassicWakeBlend).
    wake_rect_prev = vector(mat, "WakeGridRectPrev", (0, 0, 25.6, 128), -2000, 2900)
    wake_blend = scalar(mat, "WakeBlend", 1.0, -2000, 3000)
    # Shore map (water depth, m): x0, y0, size (m), w = 1 when bound.
    shore_rect = vector(mat, "ShoreRect", (0, 0, 1, 0), -1800, 2800)
    # Waves at the shore (docs/shore-wash/): the wave clock (cycles), the period (s), the wave height (m), w = 1 when on
    # (AWaterSurface, FShoreWashDrive; 0 with -SailingClassicShore: the water is then drawn as before).
    surf_anchor = vector(mat, "SurfAnchor", (0, 0, 0, 0), -2000, 2950)
    shore_wash_p = vector(mat, "ShoreWash", (0, 2, 0, 0), -2000, 2800)
    sea = sea_params(mat, -2000, 2400)
    common = ["P", "Cam", "T", "Fade", "Chop"] + [f"W{i}" for i in range(NUM_LONG)] + [f"A{i}" for i in range(NUM_LONG // 4)] \
        + ["OceanA", "OceanB", "OceanMask", "OceanP", "OceanMaskRect", "DetailA", "DetailP", "WakeGrid", "WakeGridRect", "ShoreMap", "ShoreRect",
           "Sea", "SeaRect", "SeaP", "DetailD", "DetailQ", "ShoreWash", "SurfAnchor", "WakeGridPrev", "WakeGridRectPrev", "WakeBlend"]
    hull_clip = [f"HullClip{c}" for c in "ABCDEFGH"]
    ship_wake = [f"ShipWake{c}{i}" for i in range(NUM_SHIP_WAKES) for c in "AB"]
    # docs/ship-wake/ (#907): the ship wakes' code is compiled only into the ShipWakes permutation (MI_WaterV4_Ships, which
    # AWaterSurface uses where traffic has power vessels). Even skipped by a branch it cost the vertex shader 0.3-0.5 ms on
    # the lake storm view with no ships (Mac, Dec 5): registers. So two vertex nodes, the static switch picks one.
    wpo_out = [("LongN", unreal.CustomMaterialOutputType.CMOT_FLOAT4), ("LongH", unreal.CustomMaterialOutputType.CMOT_FLOAT1)]
    wpo_ships = custom(mat, V4_WPO.replace("SHIP_WAKE_TERMS", ship_wake_terms()), common + hull_clip + ["HullClipMap", "HullClipRect", "HullPatch", "PatchCPD"] + ship_wake,
                       unreal.CustomMaterialOutputType.CMOT_FLOAT3, -700, -700, extra_outputs=wpo_out)
    wpo_plain = custom(mat, V4_WPO.replace("SHIP_WAKE_TERMS", ""), common + hull_clip + ["HullClipMap", "HullClipRect", "HullPatch", "PatchCPD"],
                       unreal.CustomMaterialOutputType.CMOT_FLOAT3, -700, -400, extra_outputs=wpo_out)
    wpos = (wpo_ships, wpo_plain)

    def ship_switch(pin, y):
        sw = node(mat, unreal.MaterialExpressionStaticSwitchParameter, -500, y, parameter_name="ShipWakes", default_value=False)
        connect(wpo_ships, pin, sw, "True")
        connect(wpo_plain, pin, sw, "False")
        return sw
    wpo = ship_switch("", -500)
    wpo_long_n = ship_switch("LongN", -950)
    wpo_long_h = ship_switch("LongH", -850)
    # The player's boat (AWaterSurface::UpdateHullClip): A origin (m) and on, B/C/D her x/y/z axes in the world. The
    # rest is the main hull's shape for the V7 clip (-SailingClassicHullClip): B/C/D.w sheer z, sheer rise, sheer rise
    # from x; E bow x, stern x, widest x, half beam; F aft length, transom beam loss, centre y, bilge power; G waterline
    # mid x, half length, canoe depth, depth offset; H bow and stern overhang slopes, 1 = the V7 clip.
    defaults = ((0, 0, 0, 0), (1, 0, 0, 0.62), (0, 1, 0, 0.1), (0, 0, 1, 1), (3.45, -3.41, -0.4, 1.22), (3, 0.27, 0, 4),
                (-0.15, 2.9, 0.4, 0), (1.1, 0.5, 0, 0))
    hull_nodes = {n: vector(mat, n, v, -1800, 3000 + 100 * i) for i, (n, v) in enumerate(zip(hull_clip, defaults))}
    # docs/gpu-water/ part 3 (hull flow): the dense water patch at the hull (AWaterSurface::UpdateHullPatch: corner x, y, side
    # m, w 1 when shown), and each primitive's custom data 0 (a ring's spacing, -1 the patch): the rings drop under it.
    patch = vector(mat, "HullPatch", (0, 0, 0, 0), -2000, 4200)
    # (UE 5.8's Python has no MaterialExpressionCustomPrimitiveData, the Mac's #902 run: the node's own HLSL in a Custom
    # node, as the translator writes it: custom data float i is CustomPrimitiveData[i / 4][i % 4].)
    patch_cpd = custom(mat, "return GetPrimitiveData(Parameters).CustomPrimitiveData[0].x;", [],
                       unreal.CustomMaterialOutputType.CMOT_FLOAT1, -2000, 4300)
    for c in wpos:
        connect(patch, "RGBA", c, "HullPatch")
        connect(patch_cpd, "", c, "PatchCPD")
    for n, v in hull_nodes.items():
        for c in wpos:
            connect(v, "RGBA", c, n)
    # docs/ship-wake/: up to four passing vessels' wakes (AWaterSurface::UpdateShipWakes): A her position now (map m) and
    # heading (cos, sin), B her speed (m/s), length (m), amplitude (m; 0 = none).
    for i, n in enumerate(ship_wake):
        connect(vector(mat, n, (0, 0, 1, 0), -2200, 3000 + 100 * i), "RGBA", wpo_ships, n)
    # FHullClipMap (RGBA: bottom z, sheer z, side margin, end margin, in the boat frame) and its corner x, y and size.
    hull_map = tex("HullClipMap", 3900)
    hull_rect = vector(mat, "HullClipRect", (0, 0, 1, 1), -1800, 4000)
    for c in wpos:
        connect(hull_map, "", c, "HullClipMap")
        connect(hull_rect, "RGBA", c, "HullClipRect")
    # docs/spray/: her velocity over the ground (m/s, map frame) and speed, w = 1 when set.
    hull_v = vector(mat, "HullClipV", (0, 0, 0, 0), -1800, 4100)
    # Experimental build only. Keep normal cooks opaque. Use the actual
    # displaced world position so the depth pass and colour pass agree.
    pixel_cut = os.environ.get("SAILING_SHIP_PIXEL_CUT") == "1"
    if pixel_cut:
        mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
        mat.set_editor_property("opacity_mask_clip_value", 0.5)
        cut = custom(mat, """
            [branch] if (HullClipA.w <= 0.0 || HullClipH.z < 1.5) return 1.0;
            float3 rel = Displaced * 0.01 - HullClipA.xyz;
            float2 localXY = float2(dot(rel, HullClipB.xyz), dot(rel, HullClipC.xyz));
            float2 uv = (localXY - HullClipRect.xy) / HullClipRect.zw;
            [branch] if (any(uv < 0.0) || any(uv > 1.0)) return 1.0;
            float4 skin = HullClipMap.SampleLevel(HullClipMapSampler, uv, 0);
            float zBody = dot(rel, HullClipD.xyz);
            // Retain water under the overhangs and above the deck.
            return min(skin.b, skin.a) > 0.0 && zBody > skin.r && zBody < skin.g ? 0.0 : 1.0;
        """, ["Displaced", "HullClipA", "HullClipB", "HullClipC", "HullClipD", "HullClipH", "HullClipRect", "HullClipMap"],
                     unreal.CustomMaterialOutputType.CMOT_FLOAT1, -450, 2300)
        displaced = node(mat, unreal.MaterialExpressionWorldPosition, -850, 2300)
        connect(displaced, "", cut, "Displaced")
        for key in ("HullClipA", "HullClipB", "HullClipC", "HullClipD", "HullClipH"):
            connect(hull_nodes[key], "RGBA", cut, key)
        connect(hull_rect, "RGBA", cut, "HullClipRect")
        connect(hull_map, "", cut, "HullClipMap")
        if not MEL.connect_material_property(cut, "", unreal.MaterialProperty.MP_OPACITY_MASK):
            raise RuntimeError("Water ship pixel cut could not connect to Opacity Mask")
    interp = node(mat, unreal.MaterialExpressionVertexInterpolator, -400, -900)
    connect(wpo_long_n, "", interp, "")
    interp_h = node(mat, unreal.MaterialExpressionVertexInterpolator, -400, -800)
    connect(wpo_long_h, "", interp_h, "")
    white = unreal.load_asset("/Engine/EngineResources/WhiteSquareTexture")
    gust_tex = node(mat, unreal.MaterialExpressionTextureObjectParameter, -1800, 700, parameter_name="GustMap", texture=white)
    gust_rect = vector(mat, "GustRect", (0, 0, 3200, 1), -1800, 800)
    far_tex = node(mat, unreal.MaterialExpressionTextureObjectParameter, -2000, 700, parameter_name="WindFar", texture=white)
    far_rect = vector(mat, "WindFarRect", (0, 0, 16000, 1), -2000, 800)
    wind_slow = vector(mat, "WindSlow", (1, 0, 0, 0), -2000, 900)
    polarized = scalar(mat, "Polarized", 0.0, -2000, 1000)
    wind = vector(mat, "WindParams", (1, 0, 5, 0), -1800, 900)
    rain = scalar(mat, "Rain", 0.0, -1800, 1000)
    F1 = unreal.CustomMaterialOutputType.CMOT_FLOAT1
    shade_common = ["P", "Cam", "T", "Fade", "OceanA", "OceanB", "OceanMask", "OceanP", "OceanMaskRect", "DetailA", "DetailP", "WakeGrid", "WakeGridRect", "ShoreMap", "ShoreRect", "Sea", "SeaRect", "SeaP", "DetailD", "DetailQ", "DetailE", "ShoreWash", "SurfAnchor", "WakeGridPrev", "WakeGridRectPrev", "WakeBlend"]
    shore_contacts = tex("ShoreContacts", 3520)
    shore_response = vector(mat, "ShoreResponse", (0, 0, 0, 0), -1800, 3620)
    shade_common += ["ShoreContacts", "ShoreResponse"]
    shade_code = V4_SHADE
    if pixel_cut:
        # Locate the wet edge in the same frame as the mask, including horizontal chop.
        shade_common += ["Displaced", "HullClipH"]
        shade_code = shade_code.replace("float3(p.xy, LongN.w) - HullClipA.xyz",
                                        "(HullClipH.z > 1.5 ? Displaced * 0.01 : float3(p.xy, LongN.w)) - HullClipA.xyz")
    def shade_node(block, y):
        return custom(mat, shade_code.replace("FAR_WAKE_BLOCK", block).replace("FOAM_MEAN", FOAM_MEAN).replace("HULL_NEAR_M", os.environ.get("HULL_NEAR_M", "0.35")).replace("HULL_NEAR_SPEC", os.environ.get("HULL_NEAR_SPEC", "0.5")).replace("HULL_NEAR_DARK", os.environ.get("HULL_NEAR_DARK", "1.2"))
                   .replace("STORM_FOAM_HOLES", os.environ.get("STORM_FOAM_HOLES", "0.3")).replace("STORM_FOAM_BUMP", os.environ.get("STORM_FOAM_BUMP", "1.0"))
                   .replace("STORM_CAP_VARY", os.environ.get("STORM_CAP_VARY", "0.8")).replace("STORM_CAP_RAG", os.environ.get("STORM_CAP_RAG", "0.06"))
                   .replace("STORM_CAP_RIM", os.environ.get("STORM_CAP_RIM", "1.2")).replace("STORM_CAP_CORE", os.environ.get("STORM_CAP_CORE", "0.3"))
                   .replace("STORM_FACE_TILT", os.environ.get("STORM_FACE_TILT", "0.35")).replace("STORM_FOAM_OPACITY", os.environ.get("STORM_FOAM_OPACITY", "0.35"))
                   .replace("STORM_CREST_LIFT", os.environ.get("STORM_CREST_LIFT", "2.0")).replace("STORM_TROUGH_DARK", os.environ.get("STORM_TROUGH_DARK", "0.6")), shade_common + ["HullClipA", "HullClipB", "HullClipC", "HullClipD", "HullClipMap", "HullClipRect", "HullClipV", "LongN", "DetailB", "RippleB", "CapillaryB", "CapillaryP", "Gust", "GustRect", "WindP", "Rain", "RainHits", "RainHitsP", "RainLine", "RainLineA", "RainLineB", "FoamThreshold",
                                                  "WindFar", "WindFarRect", "WindSlow", "WindRowFade", "GustPrev", "WindFarPrev", "WindBlend", "Polarized", "Glitter", "DebugFoam", "DetailC", "CapT", "CapCal", "CapCalFar", "FoamGrid", "FoamGridRect", "FarCapSprites", "FoamTex", "FoamLife", "StormWater", "LongH", "FarCaps", "FarWakeMap", "FarWakeRect", "TouchRings", "TouchP",
                                                  "FoamMemory", "FoamMemoryRect", "FoamMemoryP", "WakeFlow", "WakeHull0", "WakeHull1", "WakeHull2", "WakeFoamCover"],
                   unreal.CustomMaterialOutputType.CMOT_FLOAT3, -700, y,
                   extra_outputs=[(o, F1) for o in SHADE_EXTRA])
    # docs/far-wake/: the lanes' pixel code only in the FarWake permutation (High and Ultra; WATER_V4_VARIANTS), so the
    # Medium water and -SailingNoFarWake don't carry it. Two shading nodes, a static switch per output.
    SHADE_EXTRA = ("Foam", "Rough", "Dark", "Spec", "OceanShare", "FoamTone", "BodyT", "Bubble", "WakeBubble", "WashAir", "ShoalLight", "BedClear")
    shade_far = shade_node(far_wake_block(), 400)
    shade_plain = shade_node("float laneSlick = 0.0, laneWhite = 0.0;", 1000)
    shade = (shade_far, shade_plain)   # connect() feeds every input to both
    if pixel_cut:
        connect(displaced, "", shade, "Displaced")
        connect(hull_nodes["HullClipH"], "RGBA", shade, "HullClipH")
    connect(shore_contacts, "", shade, "ShoreContacts")
    connect(shore_response, "RGBA", shade, "ShoreResponse")
    shade_out = {}
    for k, pin in enumerate(("",) + SHADE_EXTRA):
        sw = node(mat, unreal.MaterialExpressionStaticSwitchParameter, -450, 400 + 60 * k, parameter_name="FarWake", default_value=False)
        connect(shade_far, pin, sw, "True")
        connect(shade_plain, pin, sw, "False")
        shade_out[pin] = sw
    for n in ("HullClipA", "HullClipB", "HullClipC", "HullClipD"):
        connect(hull_nodes[n], "RGBA", shade, n)
    connect(hull_map, "", shade, "HullClipMap")
    connect(hull_rect, "RGBA", shade, "HullClipRect")
    connect(hull_v, "RGBA", shade, "HullClipV")
    wake_flow = vector(mat, "WakeFlow", (0, 0, 0, 0), -1850, 4480)
    connect(wake_flow, "RGBA", shade, "WakeFlow")
    for i in range(3):
        name = f"WakeHull{i}"
        connect(vector(mat, name, (0, 0, 0, 0), -2100, 4500+140*i), "RGBA", shade, name)
    connect(far_tex, "", shade, "WindFar")
    connect(far_rect, "RGBA", shade, "WindFarRect")
    connect(wind_slow, "RGBA", shade, "WindSlow")
    # docs/lake-streaks/: the windrows' frame cross-fade and drift, the wind maps' previous passes and their blend.
    connect(vector(mat, "WindRowFade", (0, 0, 0, 0), -2000, 950), "RGBA", shade, "WindRowFade")
    connect(node(mat, unreal.MaterialExpressionTextureObjectParameter, -2200, 700, parameter_name="GustPrev", texture=white), "", shade, "GustPrev")
    connect(node(mat, unreal.MaterialExpressionTextureObjectParameter, -2200, 800, parameter_name="WindFarPrev", texture=white), "", shade, "WindFarPrev")
    connect(vector(mat, "WindBlend", (1, 1, 0, 0), -2200, 900), "RGBA", shade, "WindBlend")
    connect(polarized, "", shade, "Polarized")
    connect(scalar(mat, "Glitter", 0.0, -2000, 1050), "", shade, "Glitter")
    connect(scalar(mat, "FarCapSprites", 0.0, -2000, 1150), "", shade, "FarCapSprites")
    # docs/far-grain/: x 1 = the far caps' fixes (0: -SailingClassicFarCaps), y the sea's peak wavelength (m), z its group
    # speed (m/s), w the caps' size against 20 kn on the lake (AWaterSurface::FarCapsParams).
    connect(vector(mat, "FarCaps", (1, 30, 3.4, 1), -2200, 1150), "RGBA", shade, "FarCaps")
    # docs/far-wake/: the lanes' map (FFarWakeMap, point sampled, wrapping) and its centre x, y, size (m), w 1 = on
    # (AWaterSurface::UpdateFarWake; 0 on Low and Medium, -SailingNoFarWake, sailing.FarWake 0).
    connect(tex("FarWakeMap", 4300), "", shade, "FarWakeMap")
    connect(vector(mat, "FarWakeRect", (0, 0, 4096, 0), -2200, 1250), "RGBA", shade, "FarWakeRect")
    connect(scalar(mat, "FoamLife", 1.0, -2000, 1200), "", shade, "FoamLife")   # docs/storm-look/: 0 = -SailingClassicFoam
    connect(scalar(mat, "DebugFoam", 0.0, -2000, 1100), "", shade, "DebugFoam")
    connect(vector(mat, "StormWater", (0, 0.5, 0, 0), -2000, 1250), "RGBA", shade, "StormWater")   # docs/blow-sea/: (strength, Hs m)
    # docs/water-touches/: the animals' rings (AWaterSurface::UpdateWaterTouches): the packed table and its corner, z = 1 on.
    connect(tex("TouchRings", 4100), "", shade, "TouchRings")
    connect(vector(mat, "TouchP", (0, 0, 0, 0), -2200, 1300), "RGBA", shade, "TouchP")
    for c in wpos:
        connect(chop, "", c, "Chop")
        for i, w in enumerate(waves[:NUM_LONG]):
            connect(w, "RGBA", c, f"W{i}")
        for i, a in enumerate(amps[:NUM_LONG // 4]):
            connect(a, "RGBA", c, f"A{i}")
    for c in wpos + shade:
        connect(pos, "", c, "P")
        connect(cam, "", c, "Cam")
        connect(time, "", c, "T")
        connect(fade, "", c, "Fade")
    connect(interp, "", shade, "LongN")
    connect(interp_h, "", shade, "LongH")
    for c in wpos + shade:
        for n in ("OceanA", "OceanB", "OceanMask", "DetailA", "WakeGrid", "ShoreMap", "DetailD", "WakeGridPrev"):
            connect(tx[n], "", c, n)
        connect(wake_rect_prev, "RGBA", c, "WakeGridRectPrev")
        connect(wake_blend, "", c, "WakeBlend")
        connect(detail_q, "RGBA", c, "DetailQ")
        connect(shore_rect, "RGBA", c, "ShoreRect")
        connect(shore_wash_p, "RGBA", c, "ShoreWash")
        connect(surf_anchor, "RGBA", c, "SurfAnchor")
        connect(ocean_p, "RGBA", c, "OceanP")
        connect(ocean_rect, "RGBA", c, "OceanMaskRect")
        connect(detail_p, "RGBA", c, "DetailP")
        connect(wake_rect, "RGBA", c, "WakeGridRect")
        connect_sea(sea, c)
    connect(tx["DetailB"], "", shade, "DetailB")
    connect(tx["DetailE"], "", shade, "DetailE")
    connect(tx["DetailC"], "", shade, "DetailC")
    connect(tx["FoamGrid"], "", shade, "FoamGrid")  # W4: the foam the caps leave (AWaterSurface's foam grid)
    # Storm water step 2: the foam's look (scripts/import_foam_texture.py).
    connect(node(mat, unreal.MaterialExpressionTextureObjectParameter, -2000, 1600, parameter_name="FoamTex", texture=foam_texture(),
                 sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR), "", shade, "FoamTex")
    connect(vector(mat, "FoamGridRect", (0, 0, 64, 0), -2000, 1500), "RGBA", shade, "FoamGridRect")
    foam_memory_inputs(mat, shade, tex)   # docs/foam-memory/
    connect(vector(mat, "CapTable", (0.5, 0.05, 0, 0), -2000, 1200), "RGBA", shade, "CapT")
    connect(vector(mat, "CapCalib", (0, 0, 0, 0), -2000, 1300), "RGBA", shade, "CapCal")
    connect(vector(mat, "CapCalibFar", (0, 0, 0, 0), -2000, 1400), "RGBA", shade, "CapCalFar")
    connect(tx["RippleB"], "", shade, "RippleB")
    connect(tx["CapillaryB"], "", shade, "CapillaryB")
    connect(capillary_p, "RGBA", shade, "CapillaryP")
    connect(scalar(mat, "WakeFoamCover", 0.0, -2000, 1700), "", shade, "WakeFoamCover")   # docs/wake-foam-cover/
    connect(gust_tex, "", shade, "Gust")
    connect(gust_rect, "RGBA", shade, "GustRect")
    connect(wind, "RGBA", shade, "WindP")
    connect(rain, "", shade, "Rain")
    # docs/rain-hits/: the hits' counts and the tier's plan (AWaterSurface, SailingRainHits). The defaults are the old rings.
    connect(vector(mat, "RainHits", (0, 0, 0, 0), -1800, 1050), "RGBA", shade, "RainHits")
    connect(vector(mat, "RainHitsP", (2, 12, 1, 30), -1800, 1100), "RGBA", shade, "RainHitsP")
    # The rain line (step 2): off by default (w 0), so the water has one rain.
    connect(vector(mat, "RainLine", (1, 0, 0, 0), -1800, 1150), "RGBA", shade, "RainLine")
    connect(vector(mat, "RainLineA", (0, 0, 0, 0), -1800, 1200), "RGBA", shade, "RainLineA")
    connect(vector(mat, "RainLineB", (0, 0, 0, 0), -1800, 1250), "RGBA", shade, "RainLineB")
    connect(thr, "", shade, "FoamThreshold")

    # Surface: foam on top (opaque, white, rough); the water body itself is light the water absorbs and scatters.
    body_albedo = vector(mat, "WaterAlbedo", (0.16, 0.18, 0.11, 1), -600, 900)        # Ray Hubbard: olive grey-green silt
    body_ext = vector(mat, "WaterExtinction", (2.6, 2.4, 3.2, 1), -600, 1000)        # 1/m: about half a metre of visibility
    # W2 (the gulf-swell handoff): the open sea's body where the swell mask lets it in (the Gulf front of Galveston),
    # blended by the mask; the same as the body where there is no sea.
    sea_albedo = vector(mat, "WaterAlbedoSea", (0.08, 0.16, 0.13, 1), -600, 1100)
    sea_ext = vector(mat, "WaterExtinctionSea", (0.62, 0.32, 0.42, 1), -600, 1200)
    albedo = node(mat, unreal.MaterialExpressionLinearInterpolate, -400, 900)
    connect(body_albedo, "", albedo, "A")
    connect(sea_albedo, "", albedo, "B")
    connect(shade_out, "OceanShare", albedo, "Alpha")
    extinction = node(mat, unreal.MaterialExpressionLinearInterpolate, -400, 1000)
    connect(body_ext, "", extinction, "A")
    connect(sea_ext, "", extinction, "B")
    connect(shade_out, "OceanShare", extinction, "Alpha")
    phase = scalar(mat, "WaterPhaseG", 0.3, -400, 1100)
    # docs/sun-glow/ (GTA 6 water research idea 1): low sun shining through the thin tops of the waves, seen looking toward
    # it. A Henyey-Greenstein forward lobe of the sun's illuminance, coloured by the body's own single scattering and a
    # metre of its extinction (so the murky lake hardly glows and the open sea glows teal), on the crests (the drawn sea's
    # height over its significant height: SunGlow.y) and steep faces, never through foam. SunGlow.x is the strength
    # (AWaterSurface: 0 with -SailingClassicSunGlow, -SailingSunGlow=<f> for stills).
    glow_in = {"P": pos, "Cam": cam, "LongN": interp, "L": node(mat, unreal.MaterialExpressionSkyAtmosphereLightDirection, -600, 1500),
               "E": node(mat, unreal.MaterialExpressionSkyAtmosphereLightIlluminance, -600, 1600),
               "SunGlow": vector(mat, "SunGlow", (1, 0.5, 0, 0), -600, 1700), "Albedo": albedo, "Ext": extinction}
    glow = custom(mat, SUN_GLOW_CODE, list(glow_in.keys()) + ["N", "Foam", "BodyT", "Bubble", "BodyColor"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -200, 1600)
    for name, n in glow_in.items():
        connect(n, "RGBA" if name == "SunGlow" else "", glow, name)
    connect(shade_out, "", glow, "N")
    connect(shade_out, "Foam", glow, "Foam")
    connect(shade_out, "BodyT", glow, "BodyT")
    connect(shade_out, "WakeBubble", glow, "Bubble")   # docs/gpu-water/ part 3: the bubbles under her wake
    foam_col = node(mat, unreal.MaterialExpressionConstant3Vector, -400, 1200, constant=unreal.LinearColor(0.85, 0.88, 0.9, 1))
    foam_rough = node(mat, unreal.MaterialExpressionConstant, -400, 1300, r=0.7)
    rough_mix = node(mat, unreal.MaterialExpressionLinearInterpolate, -200, 1300)
    connect(shade_out, "Rough", rough_mix, "A")
    connect(foam_rough, "", rough_mix, "B")
    connect(shade_out, "Foam", rough_mix, "Alpha")
    to_tangent = node(mat, unreal.MaterialExpressionTransform, -300, 500)
    to_tangent.set_editor_property("transform_source_type", unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD)
    to_tangent.set_editor_property("transform_type", unreal.MaterialVectorCoordTransform.TRANSFORM_TANGENT)
    connect(shade_out, "", to_tangent, "")
    # Ruffled water (a puff, the gust front) reflects less of the sky: scale the scattering a little darker there.
    dark_k = node(mat, unreal.MaterialExpressionMultiply, -200, 950)
    dk = node(mat, unreal.MaterialExpressionConstant, -400, 1450, r=-0.35)
    connect(shade_out, "Dark", dark_k, "A")
    connect(dk, "", dark_k, "B")
    dark_scale = node(mat, unreal.MaterialExpressionAdd, -100, 950)
    one = node(mat, unreal.MaterialExpressionConstant, -400, 1500, r=1.0)
    connect(one, "", dark_scale, "A")
    connect(dark_k, "", dark_scale, "B")
    albedo_dark0 = node(mat, unreal.MaterialExpressionMultiply, 0, 900)
    connect(bubble_glow(mat, albedo, extinction, shade_out), "", albedo_dark0, "A")   # docs/foam-memory/ (O4)
    connect(dark_scale, "", albedo_dark0, "B")
    # docs/lake-body/: the body's light leaves through the surface's transmission (BodyT).
    # BodyTransmission 0 (AWaterSurface: -SailingNoBodyTransmission) draws the body as before, for comparing.
    body_t = node(mat, unreal.MaterialExpressionLinearInterpolate, 0, 1000)
    connect(node(mat, unreal.MaterialExpressionConstant, -100, 1000, r=1.0), "", body_t, "A")
    connect(shade_out, "BodyT", body_t, "B")
    connect(scalar(mat, "BodyTransmission", 1.0, -100, 1050), "", body_t, "Alpha")
    albedo_dark = node(mat, unreal.MaterialExpressionMultiply, 100, 900)
    connect(albedo_dark0, "", albedo_dark, "A")
    connect(body_t, "", albedo_dark, "B")
    slw = node(mat, unreal.MaterialExpressionSubstrateSingleLayerWaterBSDF, 200, 600)
    foam_tinted = node(mat, unreal.MaterialExpressionMultiply, -100, 1200)  # W4: FoamTone (active crest 1, residue 0.5)
    connect(foam_col, "", foam_tinted, "A")
    connect(shade_out, "FoamTone", foam_tinted, "B")
    connect(foam_tinted, "", slw, "BaseColor")
    connect(rough_mix, "", slw, "Roughness")
    connect(shade_out, "Spec", slw, "Specular")
    connect(to_tangent, "", slw, "Normal")
    connect(shade_out, "Foam", slw, "TopMaterialOpacity")
    # Preserve each world’s extinction and depth. Light up the air below
    # the turbulent surface through the water BSDF, under the white foam.
    water_body = custom(mat, """
        float3 body = Base.rgb * lerp(float3(1,1,1),float3(0.65,0.89,1.32),Lake);
        body *= 1.0 + Lake * Shallow * float3(0.57,0.24,-0.13);
        // A shallow, sunlit bed returns diffuse light through the local
        // water colour. Retain the region's absorption and avoid white foam.
        body = lerp(body, sqrt(max(body,0.0))*float3(0.98,1.06,0.89),0.72*ClearBed);
        return lerp(body, sqrt(max(body,0.0))*float3(0.92,1.18,1.20),saturate(Air));
        """, ["Base", "Lake", "Air", "Shallow", "ClearBed"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, 100, 1160)
    connect(shade_out, "BedClear", water_body, "ClearBed")
    connect(shade_out, "ShoalLight", water_body, "Shallow")
    connect(albedo_dark, "", water_body, "Base")
    connect(scalar(mat, "LakeTint", 0.0, -300, 1930), "", water_body, "Lake")
    connect(shade_out, "WashAir", water_body, "Air")
    # Only fade scattering. Retain the regional extinction, wake bubbles, depth and reflections.
    connect(water_body, "", glow, "BodyColor")
    shadow_body = custom(mat, "return Body.rgb * (1.0 - SunGlow.w);", ["Body", "SunGlow"],
                         unreal.CustomMaterialOutputType.CMOT_FLOAT3, 130, 1210)
    connect(water_body, "", shadow_body, "Body")
    connect(glow_in["SunGlow"], "RGBA", shadow_body, "SunGlow")
    connect(shadow_body, "", slw, "WaterAlbedo")
    # Keep each region's absorption spectrum. The bottom is visible through
    # a thinner column until bubbles from a breaking wave obscure the bed.
    edge_ext = custom(mat, "return Ext.rgb * (1.0 - 0.63 * Clear * (1.0 - saturate(Air)));",
                      ["Ext", "Clear", "Air"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, 110, 1290)
    connect(extinction, "", edge_ext, "Ext")
    connect(shade_out, "BedClear", edge_ext, "Clear")
    connect(shade_out, "WashAir", edge_ext, "Air")
    connect(edge_ext, "", slw, "WaterExtinction")
    connect(phase, "", slw, "WaterPhaseG")
    for pin in ("EmissiveColor", "Emissive Color", "Emissive"):   # docs/sun-glow/
        if MEL.connect_material_expressions(glow, "", slw, pin):
            break
    else:
        raise RuntimeError("connect failed: sun glow -> the single layer water BSDF's emissive")
    MEL.connect_material_property(slw, "", unreal.MaterialProperty.MP_FRONT_MATERIAL)
    MEL.connect_material_property(with_curvature(mat, wpo, 200, 1300), "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    # The permutations (WATER_V4_VARIANTS): the ship wakes' vertex code, the far wake lanes' pixel code, or both.
    for name, (ships, far) in WATER_V4_VARIANTS.items():
        path = f"{FOLDER}/{name}"
        mi = unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else \
            ASSETS.create_asset(name, FOLDER, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        MEL.set_material_instance_parent(mi, mat)
        MEL.set_material_instance_static_switch_parameter_value(mi, "ShipWakes", ships)
        MEL.set_material_instance_static_switch_parameter_value(mi, "FarWake", far)
        MEL.update_material_instance(mi)
        unreal.EditorAssetLibrary.save_loaded_asset(mi)


# ---------------------------------------------------------------- sky, Visual V5
# FStormShape (CloudSky.h): keep these in step with the C++ (SailingSim.Visual.ShelfCloud checks the C++).
STORM = dict(ShelfLeadM=250.0, ShelfBaseM=520.0, ShelfLipM=180.0, ShelfSlope=0.85, ShelfDepthM=3500.0, ShelfTierM=700.0, CoreBehindM=700.0,
             CoreBaseM=750.0, CoreTopM=6500.0, AnvilBaseM=4800.0, AnvilAheadM=9000.0,
             # W8 (storm from the sunshine): cumulus fade near the front; the shelf's crisp edge and lit rolled face.
             CumulusFadeFarM=5000.0, CumulusFadeNearM=1500.0, ShelfEdgeM=60.0, ShelfFaceM=450.0,
             # Item 7 (shelf structure): the lit face starts this far over the base (the arcus's hard lower edge); striations
             # ShelfStriaM tall across it; the base scalloped ShelfScallopM deep in lobes ShelfScallopL apart along the front.
             ShelfFootM=20.0, ShelfStriaM=110.0, ShelfScallopM=70.0, ShelfScallopL=1400.0)

# Graphics G6: extinction of cumulus, stratus, storm and rain relative to CloudDensity (-SailingCloudLayerExt overrides).
CLOUD_EXT = (1.0, 1.0, 1.0, 1.0)
# Graphics G6: the most optical depth one march step of storm, stratus or rain may hold (fair cumulus twice that; see the
# caps in CLOUD_CODE). 1 measured smoothest on the storm stills; -SailingCloudStepDepth overrides.
MAX_STEP_DEPTH = 1.0

# docs/night-clouds/: the city glow's weight toward an azimuth (map frame), shared by the live clouds (CLOUD_CODE), the
# far clouds from the cache (M_SkyDome) and the sky's own domes' shape: GlowA/GlowB hold (azimuth, strength) pairs.
# 0.3 all round plus 1.0 toward each dome, weighted by its strength (0.3 .. 1.3). An inline block (custom nodes take no
# functions): reads gAz and GlowA/GlowB, writes gToward.
GLOW_TOWARD = """
float gToward;
{
    float gWsum = 0.0, gWdir = 0.0;
    float4 gDomes[2] = { GlowA, GlowB };
    [unroll] for (int gk = 0; gk < 4; ++gk)
    {
        float2 gd = (gk % 2 == 0) ? gDomes[gk / 2].xy : gDomes[gk / 2].zw;
        float gDa = abs(atan2(sin(gAz - gd.x), cos(gAz - gd.x)));
        gWdir += gd.y * (0.3 + exp(-gDa * gDa / 0.5));
        gWsum += gd.y;
    }
    gToward = gWdir / max(gWsum, 1e-6);
}
"""

CLOUD_CODE = """
// Visual V5: the cloud layers from the weather map (FWeatherMap: cumulus, stratus, cirrus, storm extent), each with its
// own base, top, density profile and noise; the storm's built structure (shelf cloud, rain core, anvil) from the gust
// front (FStormShape); lightning lighting the cloud from inside.
float3 p = P * 0.01;            // m, map frame
float alt = Alt * 0.01;         // m above the water
// The map lies in the clouds' drifting frame (world = field + Drift).
float2 wuv = (p.xy - Drift.xy - WRect.xy) / WRect.z;
float4 w = Wx.SampleLevel(WxSampler, float2(wuv.y, wuv.x), 0);
// Graphics G2: no cloud past the map's edge (32 km out): its clamped edge texels smeared into streaks toward the horizon.
float inMap = saturate(min(min(wuv.x, 1.0 - wuv.x), min(wuv.y, 1.0 - wuv.y)) * 25.0);
// Realism audit (docs/gulf-haze-band/): but a closed deck goes on past it at the layer's own coverage (uniform, so it can't
// streak). Stopped at 32 km, its base stood 1.6 degrees over the horizon with the clear sky's bright horizon under it.
float deckOn = smoothstep(0.8, 0.95, St.x);
w = float4(w.r * inMap, lerp(St.x * deckOn, w.g, inMap), w.b * inMap, w.a * inMap);
float altKm = alt * 0.001;
// Layer profiles: flat bases, rounded tops.
float hCu = (altKm - Cu.y) / max(Cu.z - Cu.y, 0.05);
float hSt = (altKm - St.y) / max(St.z - St.y, 0.05);
float hCi = (altKm - Ci.y) / max(Ci.z - Ci.y, 0.05);
// Graphics G1: a cumulus cell's top rises with its presence in the map (domes, taller in the middle of a cell and over
// the heated land), its base stays flat.
// C1 (round 12): a dome, not a cone. The top rose linearly with the cell's presence, which falls off toward its edge, so
// every cell came out as a pointed cone; a low power (0.3) keeps the sides steep and the top round.
// Realism audit 1 (docs/cumulus-size/): a cell's top from its size (FWeatherMap::CumulusTop: (R / R_max)^0.6, so a cell
// stands about as tall as it is wide), domed by its presence. A cell's presence saturates in its core whatever its size,
// so on presence alone (C1) every small cell stood the full height of the layer: a field of narrow pillars.
float cuSize = WxTop.SampleLevel(WxTopSampler, float2(wuv.y, wuv.x), 0).r;
// Ultra audit 1 (docs/cumulus-field/): the height grows faster than the size (cuSize is (R / R_max)^0.6, so this is about
// R^0.85): the big cells still stand about as tall as they are wide, a small one (cumulus humilis, the scraps) is a lens
// half as tall as it is wide. At cuSize itself the 200 m scraps stood 280 m tall: round balls.
// docs/cloud-ridges/: by the cell's size. At 1.4 for every cell (#313) the mid-size cells came out as flat lenses that
// stacked into layers from 3-10 km; a cumulus mediocris stands about as tall as it is wide (1.0, as before #313), and
// only the humilis scraps (cuSize under 0.25: under about 300 m across) are the shallow lenses.
float cuTop = max(pow(cuSize, lerp(1.4, 1.0, smoothstep(0.25, 0.5, cuSize))) * pow(saturate(w.r * 1.25), 0.3), 0.07);
// C1: one flat base for every cell (the day's condensation level), softened over its lowest 12%; the top fades over its
// last quarter only (fading over 70% of the height tapered every tower).
float pCu = smoothstep(0.0, 0.12, hCu) * (1.0 - smoothstep(0.75 * cuTop, cuTop, hCu));
float pSt = smoothstep(0.0, 0.12, hSt) * (1.0 - smoothstep(0.7, 1.0, hSt));
float pCi = smoothstep(0.0, 0.3, hCi) * (1.0 - smoothstep(0.6, 1.0, hCi));
// Storm structure along the front (D: metres ahead of the outflow).
float D = dot(p.xy - FrontA.xy, FrontA.zw) - FrontB.x;
// The front isn't ruler-straight: its line wanders a few hundred metres along its length (zero on the start line).
float L = dot(p.xy - FrontA.xy, float2(-FrontA.w, FrontA.z));
D += 300.0 * sin(L / 2300.0) + 150.0 * sin(L / 900.0);
// Graphics G1: the storm's walls bulge in and out by a few hundred metres (a straight-sided core read as a block from afar).
float2 sw = Curl.SampleLevel(CurlSampler, (p.xy - Drift.xy) * 0.00035, 0).rg * 2.0 - 1.0;
D += 600.0 * sw.x + 250.0 * sw.y * sin(alt * 0.0012);
float storm = 0.0, shelf = 0.0, shelfH = 0.0, shelfX = 1e6, shelfB = -1e6;
[branch] if (FrontB.y > 0.0 && w.a > 0.0)
{
    float x = SHELF_LEAD - D;
    if (x >= 0.0 && x <= SHELF_DEPTH)
    {
        float base = SHELF_BASE - 120.0 * smoothstep(0.0, 800.0, x);
        // Item 7: the base hangs in rounded lobes along the front (scallops, cusped between them), lobes about
        // SHELF_SCALLOP_L apart, their spacing wandering: kilometres, coarser than any march step. Material only, like the
        // front's wander above (FStormShape has no along-front coordinate).
        float lobeF = frac(L / SHELF_SCALLOP_L + 0.35 * sin(L / 3700.0));
        base -= SHELF_SCALLOP * sqrt(saturate(sin(3.14159265 * lobeF)));
        // W5a: the face climbs in two or three broad tiers (ledges SHELF_TIER apart, hundreds of metres tall, so the march
        // resolves them), then evenly into the storm: a smooth staircase in x (FStormShape::TierX).
        float tierA = 1.0 - smoothstep(2.0 * SHELF_TIER, 3.0 * SHELF_TIER, x);
        float xt = x - tierA * SHELF_TIER / 6.2831853 * sin(6.2831853 * x / SHELF_TIER);
        float top = base + SHELF_LIP + xt * SHELF_SLOPE;
        // W8: a crisp leading edge (the arcus), full density SHELF_EDGE behind the lip (FStormShape::Density).
        shelfX = x;
        shelf = smoothstep(0.0, SHELF_EDGE, x) * smoothstep(base, base + 25.0, alt) * (1.0 - smoothstep(top - 150.0, top, alt)) * (1.0 - smoothstep(SHELF_DEPTH - 600.0, SHELF_DEPTH, x));
        // Graphics G1: no tiers in the density: anything finer than the march step (about 190 m) aliased into grain
        // (the V5 bands too). The face is shaded smoothly instead: dark at the base, brighter up the face.
        shelfH = saturate((alt - base) / max(top - base, 1.0));
        shelfB = alt - base;
        storm = shelf;
    }
    float core = smoothstep(-CORE_BEHIND, -CORE_BEHIND - 1500.0, D) * (1.0 - smoothstep(-CORE_BEHIND - 14000.0, -CORE_BEHIND - 20000.0, D));
    float coreTop = CORE_BASE + (CORE_TOP - CORE_BASE) * FrontB.z;
    storm = max(storm, core * smoothstep(CORE_BASE, CORE_BASE + 200.0, alt) * (1.0 - smoothstep(coreTop - 1500.0, coreTop, alt)));
    if (D > -CORE_BEHIND - 15000.0 && D < ANVIL_AHEAD)
    {
        float ahead = saturate(1.0 - max(D, 0.0) / ANVIL_AHEAD);
        float lower = ANVIL_BASE + (1.0 - ahead) * 2000.0;
        // The anvil is thin ice cloud: a light veil overhead, not a second dark lid (it hid the shelf's edge, Graphics G1).
        // W8: thinning as the square of what is left ahead (FStormShape::AnvilDensity): the sun reaches the water under it.
        storm = max(storm, 0.12 * ahead * ahead * FrontB.z * smoothstep(lower, lower + 400.0, alt) * (1.0 - smoothstep(CORE_TOP - 800.0, CORE_TOP, alt)));
    }
    // W5a: no rain here. The rain under the core (and a real day's radar rain) is drawn by M_RainCurtain (W5b,
    // ASailingEnvironment::UpdateRainCurtains), so the march no longer fills the air below the cloud base.
    storm *= w.a;
    shelf *= w.a;
}
// W8: the fair cumulus fade out near the front and under the storm (FStormShape::CumulusFade): inside the deck's shade
// they were flat grey towers (round 11). nearF: how near the front this is (the deck's shade on the cloud's colour).
float nearF = FrontB.y > 0.0 ? (1.0 - smoothstep(CU_FADE_NEAR, CU_FADE_FAR, D)) * smoothstep(-CORE_BEHIND - 20000.0, -CORE_BEHIND - 14000.0, D) : 0.0;
float cu = w.r * pCu * Cu.w * (1.0 - w.a * saturate(FrontB.z) * nearF);
float st = w.g * pSt * St.w;
float ci = w.b * pCi * Ci.w;
// Conservative density: what the noise can at most leave (lets the tracer skip empty sky quickly).
Cons = saturate(cu + st + ci + storm);
float d = 0.0;
// Graphics G6: the length of this view ray's march step (m). UE's tracer spreads up to Tracer.y samples over the ray's run
// through the cloud slab (Tracer.x km thick), capped at Tracer.w km; runs under Tracer.z km get proportionally fewer.
float3 vd = normalize(p - Cam * 0.01);
float runM = min(Tracer.x * 1000.0 / max(abs(vd.z), 1e-3), Tracer.w * 1000.0);
float stepM = max(runM, Tracer.z * 1000.0) / max(Tracer.y, 1.0);
// The same sample feeds the shadow rays toward the sun, whose steps are Shadow.x km over Shadow.y samples: the light
// they carry must not jump from lit to black within one of their steps either.
float capStepM = max(stepM, Shadow.x * 1000.0 / max(Shadow.y, 1.0));
Albedo = float3(0.95, 0.95, 0.95);
Emit = float3(0.0, 0.0, 0.0);
AO = 1.0;
//@STORM_UNDERSIDE_DECL@
[branch] if (Cons > 0.001)
{
    // Graphics G1: the baked noise (Tools/clouds/make_cloud_noise.py), drifting with the wind aloft. A curl field 13 km
    // across (incommensurate with the shape's 4 km tile) warps the shape volume by up to 1.3 km, so no cloud repeats
    // within tens of kilometres (SailingSim.Visual.CloudNoise); the Worley detail
    // (667 m tile) erodes the edges.
    float3 q = (p - float3(Drift.xy, 0.0)) * 0.001;   // km
    // Filter by what a sample covers: a pixel's footprint at this distance, but never finer than the march step
    // (100-200 m): mip 0 everywhere aliased into speckle (the V5 grain).
    // Graphics G6: and never finer than this ray's actual step. Rays near the horizon cross tens of kilometres of the slab
    // in the same sample count (steps of 600 m at 50 km), where noise filtered at 160 m aliased into grain.
    // W5a: the floor follows the march instead of a fixed 160 m (set when every step was about 190 m): with the tracer
    // fitted to the layers present and the samples Ultra spends, steps near a cloud are 10-50 m, and filtering at 160 m
    // blurred every near cloud into cotton. Not below 110 m: at 50 the salt-white frosting (G8) came back on the near
    // clouds overhead.
    // pc/ultra-cloud-tops: the floor is FootFloor (110 m; Ultra sets its own, ASailingEnvironment).
    float foot = max(distance(p, Cam * 0.01) * 0.0022, max(FootFloor, stepM * 0.85));
    float shapeMip = clamp(log2(foot / 31.0), 0.0, 6.0);        // shape texel: 4 km / 128
    // Graphics G8 (round 8: "the clouds have noise"): one mip coarser. Edge erosion finer than the step frosted every
    // cloud's outline with salt-white speckle where jittered samples landed either side of a fine billow.
    float detailMip = clamp(log2(foot / 10.4) + 1.0, 0.0, 5.0);   // detail texel: 667 m / 64
    float2 cw = Curl.SampleLevel(CurlSampler, q.xy * 0.077, 0).rg * 2.0 - 1.0;
    float3 qw = q + float3(cw * 1.3, 0.0) + float3(0.0, 0.0, 0.2 * cw.x);
    // docs/cloud-ridges/: a flat cumulus base on the condensation level, its outline the cell's own. Below CU_BASE_SLICE
    // metres above the base the shape is looked up at that height, so the underside is the body's cross-section there
    // carried down flat to the base (pCu's soft 12%), and the sides bulge out of the noise right above it. (The #313 fill
    // set the lowest 120-360 m to the cell's core footprint: a vertical-sided slab wider than the body above, which from
    // 3-10 km stacked into flat layers with blade-like lips.)
    float3 qwS = float3(qw.xy, max(qw.z, Cu.y + CU_BASE_SLICE * 0.001 + 0.2 * cw.x));
    // Drift.z is the regional fair-cloud blend. Use the existing wind-advected
    // curl field to shear the upper lobes without sliding the condensation base.
    float airMix = Drift.z;
    float localHeight = saturate(hCu / max(cuTop, 0.12));
    float2 lean = airMix * localHeight * (0.48 * cw + float2(0.09, -0.045));
    qwS.xy += lean;
    // Vertically the shape varies 2.4 times faster than across (a cloud is a few hundred metres to 2 km deep): at one rate a
    // lone peak of the noise stood as a thin column under thin cloud.
    // C1 (round 12: "stacked pancakes, contour lines"): 2 times, not 2.4: squeezed that hard the noise's own layers
    // stacked into flat plates through every tower (at 1.4 they stood as columns instead).
    float4 sh = Shape.SampleLevel(ShapeSampler, qwS * float3(0.25, 0.25, 0.5), shapeMip);
    float lowFbm = sh.g * 0.5 + sh.b * 0.3 + sh.a * 0.2;     // the 500 m and 250 m octaves carry the billows
    // Perlin-Worley remapped by the low Worley octaves (Nubis): billows packed into cells, 0..1. C1: a little gentler (at 1.9 the
    // remap clipped into flat plateaus whose rims read as contour lines; at 1.5 the billows went smooth as balloons).
    float base = saturate((sh.r - (lowFbm - 1.0)) / (2.0 - lowFbm) * 1.75 - 0.62);
    float3 dq = qw * 1.5 + float3(0.0, 0.0, -0.4 * q.z);
    float3 dt = Detail.SampleLevel(DetailSampler, dq, detailMip).rgb;
    float hf = dt.r * 0.625 + dt.g * 0.25 + dt.b * 0.125;
    float n1 = base;
    float n2 = hf;
    // Cumulus: the weather map's cells, shaped by the base noise (narrowing upward into cauliflower tops over a flat
    // base), then eroded: wispy, torn edges low down, billowed ones higher up.
    // Coverage remap (Nubis): the billow noise's iso-surface is the cloud's outline, so cells are cauliflowered all round
    // rather than the map's footprint extruded; coverage narrows toward the top.
    // C1: the cumulus height profile (Nubis): full coverage over the flat base and up the sides, narrowing near the top so towers
    // round off into domes instead of standing as extruded footprints.
    float covCu = saturate(cu * (1.0 - 0.35 * smoothstep(0.5, 1.0, saturate(hCu / max(cuTop, 0.3)))));
    // Small cells keep a cloud's outline, not a disc's (realism audit Oct 23 follow-up, docs/cumulus-discs/): a small cell's
    // presence saturates in its core like a big one's (FWeatherMap), so its outline was the map's round footprint, and in
    // low sun the small lit domes in front of the big self-shadowed ones read as round holes punched through them. Its
    // coverage is broken by the shape's coarse Worley (500 and 250 m), fully for the smallest size class (cuSize under 0.3),
    // none from 0.7.
    covCu *= lerp(1.0, saturate(lowFbm * 1.8 - 0.4), 1.0 - smoothstep(0.3, 0.7, cuSize));
    // W5a: billows scale with the cloud. The weather map's cells come in many sizes (FWeatherMap::Paint) and a small cell
    // never builds past a low presence: it takes billows at twice the frequency, a big tower the full-size ones (the
    // same noise blended, never a warped frequency).
    float baseCu = base;
    [branch] if (covCu > 0.001 && w.r < 0.9)
    {
        float4 sh2 = Shape.SampleLevel(ShapeSampler, qwS * float3(0.5, 0.5, 1.0) + 0.37, min(shapeMip + 1.0, 6.0));
        float low2 = sh2.g * 0.5 + sh2.b * 0.3 + sh2.a * 0.2;
        float base2 = saturate((sh2.r - (low2 - 1.0)) / (2.0 - low2) * 1.75 - 0.62);
        baseCu = lerp(base2, base, smoothstep(0.35, 0.9, w.r));
    }
    float shapeCu = saturate((baseCu - (1.0 - covCu)) / max(covCu, 0.08)) * step(0.001, covCu);
    // Cumulus billows (docs/cumulus-billows/): packed lobes 300-800 m across (T_CloudBillow, a 3 x 1.5 km tile placed in
    // metres, so they are round in the world), filtered like the shape. Their crowns push the outline out across the cell's
    // soft margin and their creases cut it in: a cell's edge is bubbles on bubbles, not one smooth balloon (the shape
    // noise's own billows are filtered flat at cloud distances; the old erosion only moved a thin skin). The field's mean
    // (0.79) is taken out; x6 because the outline sits where the shape climbs through about a fifth of its range. Not at
    // the cell's flat base, and only inside its core (coverage over 0.4, eased in from 0): at 0.06 the lobes raised thin
    // cloud across every cell's soft margin, and summed along a ray toward the horizon that veiled the low sky white
    // (realism audit Oct 23, item 4: red over blue 0.76 at 12 deg, 0.63 before the billows and 0.64 now).
    float bl = 0.79;
    [branch] if (covCu > 0.001)
    {
        float billowMip = clamp(log2(foot / 23.4), 0.0, 6.0);   // billow texel: 3 km / 128
        bl = Billow.SampleLevel(BillowSampler, (qw + float3(lean, 0.0)) * float3(0.3333, 0.3333, 0.6667), billowMip).r;
        shapeCu = saturate(shapeCu + lerp(6.0, 3.8, airMix) * (bl - 0.79) * smoothstep(0.03, 0.25, hCu) * smoothstep(0.0, 0.4, covCu));
        // pc/ultra-cloud-tops (Ultra only, Billow2 > 0): lobes on the lobes, the cauliflower of a sunlit top. The same billow
        // field at three times the frequency (100-270 m lobes, a 1 km tile), on the cell's upper part, filtered by the same
        // footprint (never finer than the march step: CLAUDE.md's no-alias rule).
        [branch] if (Billow2 > 0.0)
        {
            float bl2 = Billow.SampleLevel(BillowSampler, qw * float3(1.0, 1.0, 2.0) + 0.53, clamp(log2(foot / 7.8), 0.0, 6.0)).r;
            shapeCu = saturate(shapeCu + Billow2 * 3.0 * (bl2 - 0.79) * smoothstep(0.2, 0.55, hCu) * smoothstep(0.2, 0.6, covCu));
        }
    }
    // Graphics G8: eroded by the detail's coarse octaves (the 16- and 32-cell ones speckled the edges), and a crisper
    // ramp from edge to body: fair cumulus has a hard, sunlit outline, not a feathered, painted one.
    float hfCu = dt.r * 0.8 + dt.g * 0.2;
    // C1: the billows build upward (Nubis): next to nothing eaten from the base (one flat base for every cell), wispy
    // erosion just above it, billowed (inverted Worley) higher up where the bubbles rise.
    float ero = lerp(0.15 * hfCu, 0.55 * (1.0 - hfCu), smoothstep(0.05, 0.45, hCu));
    // Crisp, sunlit tops and soft bases: the edge-to-body ramp steepens with height. To 4 at the top, not 6 (realism audit
    // Oct 23, item 4): with the billows' lobes in the outline, 6 made an edge finer than the march step, and its jittered
    // samples frosted every small cloud with a grainy white rim.
    // pc/ultra-cloud-tops: the top's ramp is EdgeTop (4; Ultra, whose near steps are a few tens of metres, sets its own).
    float dCu = saturate((shapeCu - ero * saturate(1.0 - shapeCu * 1.5)) * lerp(2.5, EdgeTop, saturate(hCu * 1.5))) * 1.6;
    // Fair cumulus: integrate a dilute mantle as well as the condensing
    // core. The old steep ramp reached the optical-depth cap almost at
    // the outline, turning every sun-facing edge into a bright shell.
    // Both fields drift in map space and use the march-filtered octaves.
    float fair = (1.0 - saturate(FrontB.y)) * (1.0 - deckOn);
    float mist = saturate(0.48 + 0.52 * airMix) * fair;
    float shear = 0.19 * cw.y + 0.12 * cw.x;
    float mass = 0.56 * baseCu + 0.16 * lowFbm + 0.28 * sh.r;
    // The small Worley channels curl around the larger lobes. Filtered by
    // shapeMip, they disappear naturally on long rays through the horizon.
    float tufts = 0.68 * (sh.a - sh.g) + 0.38 * (sh.b - sh.g);
    float ridges = 2.05 * (bl - 0.79) + 0.45 * (hfCu - 0.5) + tufts;
    float fill = covCu * (0.72 + 0.28 * mass) + mass - 0.99 + ridges + shear;
    float cuCore = smoothstep(0.09, 0.73, fill);
    float fringe = smoothstep(-0.24, 0.48, fill) * smoothstep(0.0, 0.57, cu);
    float lift = smoothstep(0.0, 0.2, localHeight) * (1.0 - smoothstep(0.72, 1.0, localHeight));
    float vapour = lift * (0.013 * fringe + 0.78 * cuCore * cuCore * (0.3 + 0.7 * shapeCu));
    dCu = lerp(dCu, vapour * smoothstep(0.0, 0.22, cu), mist);
    float dSt = saturate((st - (1.0 - n1) * 0.3) * 1.6 - (1.0 - n2) * 0.15 * smoothstep(0.25, 0.0, hSt));
    float dCi = saturate((ci - (1.0 - n1) * 0.6) * 1.5);
    // The storm: the shelf cloud's underside smooth and banded, the core dense, the anvil fibrous.

    // W8: all of the storm's own shaping under one branch (fair-weather samples skip it: Mac gate, helm-eye High).
    float nearBase = 0.0, lip = 0.0, faceS = 0.0, dSm = 0.0, nS = 0.5;
    float chW = 0.0, underTone = 1.0;   // docs/sky-churn/
    [branch] if (storm > 0.0)
    {
        // The storm's base is turbulent: lumpy, sagging, torn (strong small-scale erosion in its lowest few hundred metres).
        nearBase = 1.0 - smoothstep(CORE_BASE, CORE_BASE + 500.0, alt);
        // Storm cloud uses the coarser shape octaves (a big dense mass at 100-200 m steps speckled with the fine ones); the
        // shelf's face is smooth, its base and the core's ragged.
        nS = saturate(lerp(sh.g * 1.25 - 0.1, base, 0.5));   // the billows too: a tower's cauliflower sides
        //@STORM_CHURN@
        // The lip (the shelf's first few hundred metres) keeps a clean edge.
        lip = shelf * (1.0 - smoothstep(0.0, 500.0, SHELF_LEAD - D));
        // W5a: the storm's interior is smooth: the billow erosion bites only near its outline (where the built density ramps
        // off) and underneath; the fine detail only underneath, so the shelf's face reads as broad smooth tiers over a torn
        // base (round 10: the storm's mass was frosted all through).
        float edgeS = max(saturate((1.0 - storm) * 2.5), nearBase);
        // W8: under the shelf the torn base takes the coarse billows only (nS), never the fine detail: the detail varied
        // faster than the march step there and frosted the base with speckle (round 11's bay storm). The core keeps it.
        float torn = lerp(1.0 - n2, 1.0 - nS, saturate(shelf * 2.0));
        // W8: the shelf's sloping face above its base (FStormShape::ShelfShade) is a smooth, sunlit surface, the rolled lip
        // (SHELF_FACE deep behind the leading edge) brightest: almost no erosion there, so its edge is a clean arc, not froth.
        // Item 7: the face starts SHELF_FOOT over the base, a hard lower edge (the arcus line over the dark underside), not a
        // ramp over a quarter of the face's height (150 m soft at its middle). The ramp is never shorter than this ray climbs
        // in one step (a near-level ray climbs 15-50 m a step; one looking steeply up gets the wider ramp).
        float footRamp = max(30.0, 1.5 * stepM * abs(vd.z));
        [branch] if (shelf > 0.0) faceS = smoothstep(SHELF_FOOT, SHELF_FOOT + footRamp, shelfB) * smoothstep(0.03, 0.10, shelfH) * lerp(0.6, 1.0, 1.0 - smoothstep(0.33 * SHELF_FACE, SHELF_FACE, shelfX));
        dSm = saturate((storm - (1.0 - nS) * lerp(0.2, 0.35, saturate(alt / 6000.0)) * (1.0 - 0.7 * max(lip, 0.85 * shelf * (1.0 - nearBase))) * lerp(0.25, 1.0, edgeS) * (1.0 - 0.85 * faceS * shelf) - torn * 0.35 * nearBase * (1.0 - lip)) * 1.6);
        //@STORM_UNDERSIDE@
    }
    // Graphics G6: each layer's extinction relative to the full CloudDensity (Ext: cumulus, stratus, storm; w, the rains, unused since W5a). The grain
    // in the storm skies was optical depth per march step: at 0.1 /m over a 190 m step every ray went opaque inside one
    // step, so each pixel was lit at whatever depth its jittered sample landed (bright skin or dark interior). A storm's
    // mass and a stratus deck at a fifth of that take several steps to close and the march averages the light; the
    // contrast comes from the shading below (dark bases, lit faces), not from the edge's opacity.
    // Graphics G6: no more than MaxStepDepth of optical depth in one march step. Denser than that, a ray goes opaque within a step and
    // the pixel is lit at whatever depth its jittered sample landed (bright skin or dark core): the frosted grain. Capped,
    // cloud closes over two or three steps and the march averages its light; thick cloud stays opaque. The storm and rain
    // are capped by the longer of the view and shadow steps (their light came through 400 m shadow steps that were
    // all-or-nothing); fair cumulus only by the view step, so its sunlit tops keep their shaded bases.
    // Cumulus: 1.5 times the storm's (G8: at 2 its skin frosted). W5a: it is the step that's fitted now, not the cap
    // (QualityCVars: on Ultra near rays keep all their samples, 19 m steps under a deck), so near cumulus keep their real
    // density and the cap binds only on long runs (at 4 the grain came straight back at the engine's 94 m near steps).
    // pc/near-cloud-grain (docs/near-cloud-grain; Ultra only, CapFloor > 0): those short near steps still let a cumulus base
    // close within one step, and the half-resolution trace showed its jitter as grain under the cloud overhead. The cap is
    // taken as if the step were at least CapFloor long, so it binds near the camera only (far steps are longer than that).
    float cV = Tracer.y > 0.0 ? 1.5 * MaxStepDepth / (max(stepM, CapFloor) * Density) : 1e6;
    // Graphics G8 (round 8: "the clouds have noise"): storm and rain at 0.6 of it. Measured on game-08 (-SailingCloudStepDepth):
    // 0.6 smoothed the storm's grain and kept its dark mass, 0.4 washed it grey; more view samples (160) didn't help.
    float cS = Tracer.y > 0.0 ? 0.6 * MaxStepDepth / (capStepM * Density) : 1e6;
    // A stratus deck is flat and even (little for the jitter to catch): three times the storm's by the view step, so an
    // overcast stays thick and grey (capped by the shadow step it thinned to an optical depth under 2 and went beige).
    float cT = Tracer.y > 0.0 ? 3.0 * MaxStepDepth / (stepM * Density) : 1e6;
    // W8: the shelf's rolled front face (FStormShape::ShelfShade), lit and pale below.
    float face = faceS * shelf;
    // Item 7: the face is a hard surface. Capped like the rest of the storm (0.6 per shadow step) a ray ran 400-500 m into
    // it before closing, so the lit skin mixed with the dim storm behind it into a translucent, frosted veil. Its light is
    // emitted (below) and its tone varies only over hundreds of metres along the ray, so it can close within a view step
    // or two without grain: the first samples in take nearly the same light. FACE_STEP_DEPTH 1.5 (about two steps): at 3
    // (one step) the shade change over the face's first few hundred metres showed as grain (+30% on the near stills,
    // docs/shelf-structure/). (Its scattering is cut by FACE_SCATTER_CUT.)
    float cF = Tracer.y > 0.0 ? FACE_STEP_DEPTH * MaxStepDepth / (stepM * Density) : 1e6;
    float cSm = lerp(cS, max(cS, cF), face);
    d = max(max(min(dCu * Ext.x, cV), min(dSt * Ext.y, cT)), max(dCi, min(dSm * Ext.z, cSm)));
    // Darker, wetter storm cloud scatters less to the eye; bases sit in their own shadow (height ambient occlusion).
    // Only the low storm cloud (shelf, core) is dark and wet; the anvil's ice stays bright.
    // The fade sits under the anvil (ANVIL_BASE 4.8 km): from 3 km the shelf's upper tiers and the core's flanks read as pale ice.
    // Wet by the storm's own density, not only its share of d: where the stratus deck runs into the storm it took the
    // larger share and the storm's mass came out white (game-08's pale band over the shelf).
    // Cloud inside the storm's extent (the map's w.a), cumulus and stratus too, sits in the deck's shade: lit white, the
    // fair cells under it made game-08's pale band in front of the shelf.
    // W8: only near the front (nearF): far ahead, fair cells in the storm's lateral extent stay sunlit white.
    float wet = saturate(max(max(dSm / max(d, 1e-3), dSm * 2.0), max(storm * 3.0, w.a * 2.0 * nearF))) * (1.0 - smoothstep(4500.0, 5500.0, alt));
    // Storm sky fix (Oct 15 2026, docs/storm-prescreen): the storm's own cloud is dark wherever the viewer stands. It was
    // darkened by the camera's cloud darkness (FrontB.w), so a storm seen from the sunshine ahead of its front (blind-test
    // game-04: a sunlit boat against what should be a dark storm sky) kept a white, pale-grey wall. Slate, a little blue.
    Albedo = lerp(float3(0.96, 0.96, 0.96), float3(0.19, 0.21, 0.26), wet);
    // The storm's base sits in deep shadow.
    // Graphics G8 ("clouds look like a cartoon"): fair cumulus sits on flat, grey bases in its own shade, the sunlit
    // domes white above them; at 0.75 the whole cloud read as one evenly white, painted shape.
    // W5a: darkened by depth into the cloud, not by altitude: the painted-on height gradient made every cloud the same.
    // The outline (shapeCu near 0) takes the sky's light from all sides and glows; deep inside, the occlusion grows with
    // the cell's build (cuTop), so a towering cell has a dark, heavy base and a small puff stays light all through;
    // the upper half of a cell, open to the sky above, keeps most of it.
    float depthIn = saturate(shapeCu * 1.4);
    float under = 1.0 - smoothstep(0.0, 0.5, saturate(hCu));
    float aoCu = 1.0 - 0.12 * depthIn - under * lerp(0.15, 0.5, saturate(cuTop)) * (0.4 + 0.6 * depthIn);
    aoCu = lerp(aoCu, 1.0 - cuCore * (0.16 + 0.48 * (1.0 - localHeight)), mist);
    AO = lerp(1.0, 0.2, wet * saturate(1.0 - alt / 4000.0)) * lerp(1.0, aoCu, saturate(min(dCu * Ext.x, cV) / max(d, 1e-3)));
    // The shelf (Graphics G1): its base in its own shadow, its face brighter as it rises.
    // Its front faces the clear sky behind the observer and reads lighter than the underside (the lip's pale roll over a
    // dark base): both over hundreds of metres, which the march resolves.
    // W8: the rolled front face (SHELF_FACE deep, above the base) is pale and lit, the underside behind it dark slate
    // (FStormShape::ShelfShade, SailingSim.Visual.ShelfCloud).
    AO *= lerp(1.0, lerp(0.25, 0.8, shelfH), shelf);
    AO = saturate(AO * underTone);   // docs/sky-churn/: the underside's mottling (1 without it; the pale gaps never past 1)
    //@STORM_UNDERSIDE_APPLY@
    // Its sunlit face glows by emission, not by the march's scattering: the scattered light jumps between the lit skin
    // and the dark interior from one jittered sample to the next (the grain), while light emitted in proportion to the
    // extinction (here d * Density, per metre) integrates to the same radiance wherever the ray closes. SunLum: the sun's
    // luminance on a white diffuser (rgb), w the sun's direction's elevation sine; SunDir its direction (map frame).
    // The face looks along the front's travel and leans back up its slope; wrapped Lambert, pale grey (0.5: with the
    // march's own scattering on top, 0.7 clipped to white).
    // (Only where there is shelf: fair-weather samples skip it, Mac gate helm-eye High.)
    [branch] if (face > 0.0)
    {
    float3 faceN = normalize(float3(FrontA.zw, 0.75));
    float faceLit = saturate(0.25 + 0.75 * dot(faceN, SunDir.xyz));
    // Structure, all of it at the march's scale or coarser (the G1 rule): the tiers' risers (steep, facing out) lit
    // brighter than their ledges, the coarse billows (nS, filtered at the step), and the face dimming back into the storm
    // as the deck above shades it.
    float riser = 0.5 - 0.5 * cos(6.2831853 * shelfX / SHELF_TIER) * (1.0 - smoothstep(2.0 * SHELF_TIER, 3.0 * SHELF_TIER, shelfX));
    float faceTone = lerp(0.75, 1.1, riser) * lerp(0.7, 1.15, nS) * lerp(1.0, 0.3, smoothstep(SHELF_FACE, 1800.0, shelfX)) * lerp(0.8, 1.2, shelfH);
    // Item 7: the face's laminar striations, bands SHELF_STRIA tall wandering a little along the front, each lit at its
    // top and shaded under its ledge. In height, which a level ray hardly crosses within a step (the face closes within
    // one or two, so its tone is the first samples'); faded out where one step climbs more than half a band (rays looking up
    // into it), so nothing varies faster than the march.
    float striaF = frac((shelfB + 25.0 * sin(L / 900.0) + 12.0 * sin(L / 330.0)) / SHELF_STRIA);
    float stria = smoothstep(0.0, 0.3, striaF) * (1.0 - 0.8 * smoothstep(0.65, 1.0, striaF));
    faceTone *= lerp(1.0, lerp(0.6, 1.15, stria), saturate(1.0 - 2.0 * stepM * abs(vd.z) / SHELF_STRIA));
    // FACE_PALE 0.02 (realism audit item 5): at W8's 0.3 the face read near white once #255 made it opaque (it closes
    // within two steps now, so it shows its full emitted light, not a share of it): photos show dark slate with paler bands.
    Emit += SunLum.rgb * (FACE_PALE * faceLit * faceTone) * face * d * Density;
    Albedo *= 1.0 - FACE_SCATTER_CUT * face;
    }
    // docs/overcast-brightness/: a closed deck's underside glows with the sunlight diffused down through it (the diffuse
    // transmission of a stratus deck of optical depth about 20 is a quarter to a third), which a march dominated by single
    // scattering leaves dark. Emitted in proportion to the extinction like the shelf's face, so an opaque base reads
    // DeckGlow.x (ASailingEnvironment: 0.3 x the closed deck x (1 - its darkness)) x the sun on a level white surface. The
    // sky light captures it and lights the ground under the deck with it.
    [branch] if (DeckGlow.x > 0.0 && SunLum.w > 0.0)
    {
        float stShare = saturate(min(dSt * Ext.y, cT) / max(d, 1e-3));
        // A closed deck still varies in optical thickness. Modulate diffuse
        // transmission in the drifting frame without punching blue holes.
        float folds = saturate(0.39 + 0.58 * cw.y - 0.32 * cw.x + 1.05 * (sh.r - 0.5) + 0.36 * (lowFbm - 0.5));
        float3 diffuseDeck = lerp(float3(0.40,0.46,0.55), float3(1.06,1.08,1.10), folds);
        Emit += SunLum.rgb * (DeckGlow.x * SunLum.w * stShare * UNDER_MOD) * d * Density * lerp(float3(1,1,1), diffuseDeck, Drift.w);
    }
    // docs/night-clouds/: at night the towns light the clouds from below: the light thrown up off their streets reaches
    // the bases and dies into each layer above them (600 m), strongest over the cities (GlowToward, the domes seen from
    // the camera). Emitted in proportion to the extinction like the shelf's face, so an opaque base reads GlowLum and a
    // thin edge its share: the clouds keep their shape, warm and brighter than the clear sky between them. Everything
    // here varies over kilometres, coarser than the march. GlowLum.w: 1 at night.
    [branch] if (GlowLum.w > 0.0)
    {
        float2 rel = p.xy - Cam.xy * 0.01;
        float gAz = atan2(rel.y, rel.x);
        //@GLOW_TOWARD@
        float toward = gToward;
        float aboveCu = max(hCu, 0.0) * max(Cu.z - Cu.y, 0.05), aboveSt = max(hSt, 0.0) * max(St.z - St.y, 0.05);
        // (d is the densest layer's capped extinction: the same layer's height above its base decides.)
        float fromBelow = saturate(max(max(min(dCu * Ext.x, cV) * exp(-aboveCu / 0.6), min(dSt * Ext.y, cT) * exp(-aboveSt / 0.6)), 0.3 * d) / max(d, 1e-4));
        // (0.1: the volumetric cloud's emission against the sky material's units, fitted to a lit overcast deck at night:
        // warm brown overhead, as the far clouds' glow. At 1 it sat on the tone curve's white shoulder.)
        Emit += GlowLum.rgb * (0.1 * toward * fromBelow * (1.0 - wet * 0.5)) * d * Density;
    }
    // Lightning inside the cloud: lights it from within around the strike.
    float r = distance(p, Flash.xyz);
    Emit += float3(0.75, 0.8, 1.0) * Flash.w * exp(-r / 1800.0) * d * 40.0 + DEBUGSTORM;
}
// C2 (the sky cache): with it on, the live march draws only the near clouds, fading out over CacheSplit.x to .y metres
// from the camera; M_CloudCache draws the rest into the sky dome's panorama, fading in over the same band.
d *= 1.0 - CacheSplit.z * smoothstep(CacheSplit.x, CacheSplit.y, distance(p, Cam * 0.01));
return d * Density;
"""


# docs/sky-churn/ (storm plan rank 2): the storm cloud churns. Its own blocks, injected into CLOUD_CODE at the markers by
# churn_code(), so the rest of the cloud shader is unchanged. Churn (M_CloudLayers' vector, ASailingEnvironment::UpdateStormSky,
# StormSky.h): x the rise (m), y the amount (0: off, the blocks are skipped), zw the underside's drift (m, map frame). Both
# are rigid shifts of the noise (never a warp: nothing stretches however long it runs), capped in C++ (8 and 12 m/s), and
# the rise fades out from CHURN NearM to FarM from the camera, before the sky cache's panorama (no time term there: its
# strips are marched over four seconds). The underside (docs/storm-underside/) is the storm front's own frame, not the churn.
# Keep NearM and FarM in step with kChurnNearM and kChurnFarM (StormSky.h).
CHURN = dict(NearM=2500.0, FarM=4500.0)

# docs/storm-underside/ (Dec 11 rework): the storm's textured underside, the "whale's mouth" behind the shelf's lip. Every
# look value is a run-time number (CloudUnderA/B/C, set by ASailingEnvironment from UNDER defaults in SailingEnvironment.cpp,
# -SailingUnder=<12 numbers> overrides), so one rebuild carries the whole look search. Kept here for the docs and the
# checker only: the shader reads the parameters.
#   A: x the deck glow's modulation depth (DeckGlow x 1 +- x by the field, mean-free: Dec 12, check A found the sky-light
#      and albedo cuts dead), y pale gain (emission x SunLum on the faces), z lump share (0: all
#      rolls behind the lip, 1: all lumps), w slope gain (how strongly the pale follows the rolls' forward-facing slopes)
#   B: x roll wavelength (m), y the clear slot's reach behind the lip (m, e-folding), z warp (m the coarse shape bends the
#      rolls), w debug mode (0 off; 1 field paint; 2 flat pale emission; 3 sky light off; 4 albedo halved; 5 deck glow off where
#      the field is; on the base only)
#   C: x spare (was the pouches' albedo share; unused since Dec 12), y the pale faces' threshold on the field (0: the
#      whole field glows, an even veil; 0.6: only the most lit faces), z the field paint's strength, w how far over the storm's base the block reaches (m)
UNDER = dict(A=(0.0, 0.012, 0.35, 1.0), B=(900.0, 2500.0, 350.0, 0.0), C=(0.5, 0.0, 2.0, 400.0))

STORM_CHURN_CODE = """
        // docs/sky-churn/: the storm's texture rises up the shelf's face and back over it (the roll), one more shape sample,
        // filtered like the rest (shapeMip): a rigid shift, never finer than the march. chW: the churn here (fades by distance).
        [branch] if (Churn.y > 0.0)
        {
            chW = Churn.y * (1.0 - smoothstep(CHURN_NEAR, CHURN_FAR, distance(p, Cam * 0.01)));
            [branch] if (chW > 0.0)
            {
                float3 rise = normalize(float3(-FrontA.zw * 0.35, 1.0));
                float4 shc = Shape.SampleLevel(ShapeSampler, (qwS - rise * (Churn.x * 0.001)) * float3(0.25, 0.25, 0.5), shapeMip);
                float lowc = shc.g * 0.5 + shc.b * 0.3 + shc.a * 0.2;
                float basec = saturate((shc.r - (lowc - 1.0)) / (2.0 - lowc) * 1.75 - 0.62);
                nS = lerp(nS, saturate(lerp(shc.g * 1.25 - 0.1, basec, 0.5)), chW);
            }
        }
"""

STORM_UNDERSIDE_DECL = """
float uW = 0.0, uR = 0.5, uLit = 0.0, uDark = 0.0, uMod = 1.0;   // docs/storm-underside/ (top level: read after the march's block)
int uDbg = 0;
"""

STORM_UNDERSIDE_CODE = """
        // docs/storm-underside/ (Dec 11 rework): the textured underside, the "whale's mouth" behind the shelf's lip. A relief
        // field R (0..1, mean 0.5: how far the base hangs at this point) in the storm's own frame, so it travels with the
        // front: rolls parallel to the front line just behind the lip (a wave in D, its phase bent by the front's wander and
        // the coarse shape nS, so no two are alike or straight), giving way to lumps (nS, filtered at the march step) further
        // back. Nothing in it varies faster than about four march steps: the rolls fade where one step crosses a quarter of
        // their wavelength. It changes only the base's tone, never its density (shape, shadows and rain timing stay main's):
        // pale faces by emission in proportion to the extinction (the shelf face's way, which reaches the screen where the
        // sky light under the deck does not), dark pouches by varying deck glow. View samples only
        // (ShadowSampleDistance 0), and only in the storm's lowest UnderC.w metres, not the lip's clean edge.
        [branch] if (UnderOn > 0.0 && ShadowD <= 0.0 && lip < 0.99)
        {
            float baseAbove = shelf > 0.01 ? shelfB : alt - CORE_BASE;
            uW = (1.0 - smoothstep(0.5 * max(UnderC.w, 1.0), max(UnderC.w, 1.0), baseAbove)) * (1.0 - lip) * smoothstep(0.0, 0.05, storm);
            // Gone by the sky cache's split (CacheSplit.x, 4.5 km): the cache has no emission, so its darkening alone drew a
            // hard dark band along the horizon where the panorama takes over (Mac check A, Dec 12). The cache's own copy is 0.
            uW *= 1.0 - smoothstep(CacheSplit.x - 1000.0, CacheSplit.x, distance(p, Cam * 0.01));
            uDbg = int(UnderB.w + 0.5);
            [branch] if (uW > 0.0)
            {
                float back = SHELF_LEAD - D;   // m behind the lip (the front's wander and bulges included)
                float wl = max(UnderB.x, 200.0);
                float ph = 6.2831853 * (back + UnderB.z * (nS - 0.5) * 2.0 + 0.15 * wl * sin(L / 1900.0)) / wl;
                float sp = sin(ph), cp = cos(ph);
                // The march resolves the rolls only where one step crosses less than a quarter of a wavelength.
                float hStep = UNDER_STEP * length(vd.xy);
                float rollW = (1.0 - smoothstep(0.25 * wl, 0.5 * wl, hStep)) * (1.0 - UnderA.z) * lerp(1.0, 0.4, smoothstep(300.0, 3000.0, back));
                float lumpR = saturate(0.5 + (nS - 0.5) * 2.0);
                uR = lerp(lumpR, 0.5 + 0.5 * sp, rollW);
                // Lit: a roll's face where the base hangs lower further back faces the clear slot ahead of the storm (the
                // wave's own derivative, no extra read); a lump by how far it hangs. The slot's light fades behind the lip.
                float litRoll = saturate(0.5 + 0.5 * UnderA.w * cp);
                float lit = lerp(lumpR, litRoll, rollW);
                float slot = exp(-max(back, 0.0) / max(UnderB.y, 100.0));
                // Pale faces: only the part of the field over the threshold UnderC.y glows, so a high threshold leaves a few
                // bright faces on the plain deck instead of an even veil (check A, Dec 12: 85% of the lift was even).
                uLit = saturate((lit - UnderC.y) / max(1.0 - UnderC.y, 0.05)) * slot * uW;
                // The deck's own glow (DeckGlow, below), modulated about its mean: brighter on the lit faces, darker in the
                // pouches, by UnderA.x. Mean-free, so the deck's level stays main's while it takes the field's texture.
                uMod = max(1.0 + UnderA.x * (2.0 * lit - 1.0) * uW, 0.0);
            }
        }
"""

STORM_UNDERSIDE_APPLY = """
    // docs/storm-underside/: the underside's tone (or a debug probe), on view samples near the storm's base only.
    [branch] if (uW > 0.0)
    {
        // The sun's light on a level surface, gone with the sun (no glow at dusk or night: #932's lesson).
        float uSun = saturate(SunLum.w * 8.0);
        // Debug 5: the deck's own glow taken away where the field is (what lights the plain deck?); other probes leave it.
        if (uDbg != 0) uMod = uDbg == 5 ? 1.0 - uW : 1.0;
        [branch] if (uDbg == 0)
        {
            Emit += SunLum.rgb * (UnderA.y * uLit * uSun) * d * Density;
        }
        else if (uDbg == 1)
        {
            // Field paint: R as false colour (red hangs low, blue the pouches), lit by nothing else.
            Albedo = float3(0.0, 0.0, 0.0);
            Emit = float3(uR, 0.15, 1.0 - uR) * (UnderC.z * uW) * d * Density;
        }
        else if (uDbg == 2) Emit += SunLum.rgb * (UnderA.y * uW * uSun) * d * Density;   // the pale lever, flat
        else if (uDbg == 3) AO *= 1.0 - uW;                                             // the sky light, off
        else if (uDbg == 4) Albedo *= 1.0 - 0.5 * uW;                                   // the albedo, halved
    }
"""


def churn_code(code, churn=True, under=True):
    """CLOUD_CODE with the churn and underside blocks in (docs/sky-churn/, docs/storm-underside/), each only if asked: a block
    left in but switched off at run time still cost the march about 0.3 ms on the Mac's High (its registers), so the variants
    that don't use a block are built without it (CLOUD_VARIANTS). SAILING_CLASSIC_SKY_CHURN=1 builds every variant without them."""
    import os
    if os.environ.get("SAILING_CLASSIC_SKY_CHURN"):
        churn = under = False
    c = code.replace("//@STORM_CHURN@", STORM_CHURN_CODE.strip("\n") if churn else "")
    for marker, block in (("//@STORM_UNDERSIDE_DECL@", STORM_UNDERSIDE_DECL), ("//@STORM_UNDERSIDE@", STORM_UNDERSIDE_CODE),
                          ("//@STORM_UNDERSIDE_APPLY@", STORM_UNDERSIDE_APPLY)):
        c = c.replace(marker, block.strip("\n") if under else "")
    c = c.replace("UNDER_MOD", "uMod" if under else "1.0")
    for k, v in (("CHURN_NEAR", CHURN["NearM"]), ("CHURN_FAR", CHURN["FarM"])):
        c = c.replace(k, repr(float(v)))
    return c


def cloud_code(churn=True, under=True, under_step="stepM"):
    import os
    # under_step: the march step the underside's rolls are resolved against (the sky cache's own coarser step there).
    c = churn_code(CLOUD_CODE, churn, under).replace("UNDER_STEP", under_step).replace("//@GLOW_TOWARD@", GLOW_TOWARD).replace("DEBUGSTORM", "float3(dSm * 50.0, 0.0, 0.0)" if os.environ.get("SAILING_DEBUG_STORM") else "0.0")
    if os.environ.get("SAILING_DEBUG_LAYERS"):
        # Which layer is which: cumulus red, stratus green, storm blue (albedo, so exposure is untouched).
        c = c.replace("    // Lightning inside the cloud", "    Albedo = normalize(float3(dCu, dSt, dSm) + 1e-4) * 0.9;\n    // Lightning inside the cloud")
    import os as _os
    c = c.replace("CU_BASE_SLICE", _os.environ.get("CU_BASE_SLICE", "60.0"))
    c = c.replace("FACE_PALE", _os.environ.get("W8_FACE_PALE", "0.02")).replace("FACE_SCATTER_CUT", _os.environ.get("W8_FACE_CUT", "0.9")).replace("FACE_STEP_DEPTH", _os.environ.get("SHELF_FACE_DEPTH", "1.5"))
    for k, v in (("SHELF_LEAD", STORM["ShelfLeadM"]), ("SHELF_BASE", STORM["ShelfBaseM"]), ("SHELF_LIP", STORM["ShelfLipM"]),
                 ("SHELF_SLOPE", STORM["ShelfSlope"]), ("SHELF_DEPTH", STORM["ShelfDepthM"]), ("SHELF_TIER", STORM["ShelfTierM"]), ("CORE_BEHIND", STORM["CoreBehindM"]),
                 ("CORE_BASE", STORM["CoreBaseM"]), ("CORE_TOP", STORM["CoreTopM"]), ("ANVIL_BASE", STORM["AnvilBaseM"]),
                 ("ANVIL_AHEAD", STORM["AnvilAheadM"]), ("CU_FADE_FAR", STORM["CumulusFadeFarM"]),
                 ("CU_FADE_NEAR", STORM["CumulusFadeNearM"]), ("SHELF_EDGE", STORM["ShelfEdgeM"]), ("SHELF_FACE", STORM["ShelfFaceM"]),
                 ("SHELF_FOOT", STORM["ShelfFootM"]), ("SHELF_STRIA", STORM["ShelfStriaM"]), ("SHELF_SCALLOP_L", STORM["ShelfScallopL"]),
                 ("SHELF_SCALLOP", STORM["ShelfScallopM"])):
        c = c.replace(k, repr(float(v)))
    return c


def cloud_tops(mat, c, y):
    """pc/ultra-cloud-tops: CLOUD_CODE's noise footprint floor (m), the cumulus top's edge ramp, the second billow octave's weight and the near-step cap floor; the defaults are every tier's
    but Ultra's (ASailingEnvironment sets Ultra's own on the cloud material)."""
    connect(scalar(mat, "CloudFootFloor", 110.0, -1600, y), "", c, "FootFloor")
    connect(scalar(mat, "CloudEdgeTop", 4.0, -1600, y + 100), "", c, "EdgeTop")
    connect(scalar(mat, "CloudBillow2", 0.0, -1600, y + 200), "", c, "Billow2")
    connect(scalar(mat, "CloudCapStepFloor", 0.0, -1600, y + 300), "", c, "CapFloor")   # pc/near-cloud-grain: Ultra's near-step cap floor (m)
    connect(scalar(mat, "CloudUnderside", 1.0, -1600, y + 400), "", c, "UnderOn")   # docs/sky-churn/: the storm's textured underside (0 off)


# docs/sky-churn/: the cloud materials per variant (name, churn block, underside block). ASailingEnvironment picks one at
# BeginPlay (Ultra the full one, Medium and High the churn one; -SailingSkyVariant=full|churn|plain for measuring); plain
# is the shader as it was before the storm sky. The sky cache never churns, so it has only two.
CLOUD_VARIANTS = (("M_CloudLayers", True, True), ("M_CloudLayers_Churn", True, False), ("M_CloudLayers_Plain", False, False))
CACHE_VARIANTS = (("M_CloudCache", True), ("M_CloudCache_Plain", False))


def connect_shadow_distance(mat, attr, c):
    """docs/storm-underside/: CloudSampleAttribute's ShadowSampleDistance (0 on a view ray's sample, over 0 on a sample
    tracing the cloud's shadow; UE 5.8 MaterialExpressions.cpp) into the cloud code's ShadowD, so the underside skips the
    shadow samples by a dynamic branch. If this engine names the pin otherwise, ShadowD is 0 (the block then runs on the
    shadow samples too, as #900's did: only the cost shows it) and the log says so."""
    for pin in ("ShadowSampleDistance", "Shadow Sample Distance", "ShadowDistance"):
        if MEL.connect_material_expressions(attr, pin, c, "ShadowD"):
            unreal.log(f"{mat.get_name()}: ShadowD <- CloudSampleAttribute.{pin}")
            return
    unreal.log_warning(f"{mat.get_name()}: no ShadowSampleDistance pin on CloudSampleAttribute; ShadowD = 0 (underside runs on shadow samples)")
    connect(node(mat, unreal.MaterialExpressionConstant, -1800, 100, r=0.0), "", c, "ShadowD")


def build_cloud_layers():
    """M_CloudLayers and its variants (CLOUD_VARIANTS)."""
    for name, churn, under in CLOUD_VARIANTS:
        build_cloud_layers_variant(name, churn, under)


def build_cloud_layers_variant(name, churn, under):
    """M_CloudLayers (Visual V5, Medium and High): the volumetric clouds from the weather map and the storm's structure."""
    mat = new_material(name)
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_VOLUME)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    mat.set_editor_property("used_with_volumetric_cloud", True)
    pos = node(mat, unreal.MaterialExpressionWorldPosition, -1600, 0)
    attr = node(mat, unreal.MaterialExpressionCloudSampleAttribute, -1600, 100)
    linear = linear_default()
    wx = node(mat, unreal.MaterialExpressionTextureObjectParameter, -1600, 200, parameter_name="WeatherMap", texture=linear,
              sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    # Graphics G1: the baked noise volumes and curl field (scripts/import_cloud_noise.py).
    tex = {n: node(mat, unreal.MaterialExpressionTextureObjectParameter, -1600, 350 + 60 * i, parameter_name=n,
                   texture=unreal.load_asset(f"/Game/Materials/Clouds/T_Cloud{n}"))
           for i, n in enumerate(("Shape", "Detail", "Curl", "Billow"))}
    vecs = {n: vector(mat, n, d, -1600, 500 + 90 * i) for i, (n, d) in enumerate((
        ("WeatherRect", (-32000, -32000, 64000, 0)), ("LayerCumulus", (0.3, 1.4, 2.6, 1)), ("LayerStratus", (0, 0.9, 1.6, 0.8)),
        ("LayerCirrus", (0, 8.5, 10, 0.25)), ("FrontA", (0, 0, 1, 0)), ("FrontB", (0, 0, 0, 0)), ("Flash", (0, 0, 0, 0)),
        ("Drift", (0, 0, 0, 0)), ("LayerExtinction", CLOUD_EXT), ("Tracer", (0, 80, 15, 50)), ("TracerShadow", (4, 10, 0, 0)),
        ("SunLum", (0, 0, 0, 0)), ("SunDir", (0, 0, 1, 0)), ("CacheSplit", (4500, 5000, 0, 0)),
        ("GlowLum", (0, 0, 0, 0)), ("GlowDomesA", (0, 0, 0, 0)), ("GlowDomesB", (0, 0, 0, 0)), ("DeckGlow", (0, 0, 0, 0)),
        ("Churn", (0, 0, 0, 0)),   # docs/sky-churn/
        ("CloudUnderA", UNDER["A"]), ("CloudUnderB", UNDER["B"]), ("CloudUnderC", UNDER["C"])))}   # docs/storm-underside/
    dens = scalar(mat, "CloudDensity", 0.02, -1600, 1300)
    F1, F3 = unreal.CustomMaterialOutputType.CMOT_FLOAT1, unreal.CustomMaterialOutputType.CMOT_FLOAT3
    wxtop = node(mat, unreal.MaterialExpressionTextureObjectParameter, -1600, 260, parameter_name="CumulusTop", texture=linear,
                 sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    c = custom(mat, cloud_code(churn, under), ["P", "Cam", "Alt", "Wx", "WxTop", "Shape", "Detail", "Curl", "Billow", "WRect", "Cu", "St", "Ci", "FrontA", "FrontB", "Flash", "Drift", "Density", "Ext", "Tracer", "Shadow", "MaxStepDepth", "SunLum", "SunDir", "CacheSplit", "GlowLum", "GlowA", "GlowB", "DeckGlow", "FootFloor", "EdgeTop", "Billow2", "CapFloor", "Churn", "UnderOn", "ShadowD", "UnderA", "UnderB", "UnderC"], F1,
               -900, 300, extra_outputs=[("Albedo", F3), ("Emit", F3), ("Cons", F1), ("AO", F1)])
    connect(pos, "", c, "P")
    connect(node(mat, unreal.MaterialExpressionCameraPositionWS, -1600, -100), "", c, "Cam")
    connect(attr, "Altitude", c, "Alt")
    connect(wx, "", c, "Wx")
    connect(wxtop, "", c, "WxTop")
    for n, t in tex.items():
        connect(t, "", c, n)
    for n, pin in (("WeatherRect", "WRect"), ("LayerCumulus", "Cu"), ("LayerStratus", "St"), ("LayerCirrus", "Ci"), ("FrontA", "FrontA"),
                   ("FrontB", "FrontB"), ("Flash", "Flash"), ("Drift", "Drift"), ("LayerExtinction", "Ext"), ("Tracer", "Tracer"), ("TracerShadow", "Shadow"),
                   ("SunLum", "SunLum"), ("SunDir", "SunDir"), ("CacheSplit", "CacheSplit"), ("GlowLum", "GlowLum"),
                   ("GlowDomesA", "GlowA"), ("GlowDomesB", "GlowB"), ("DeckGlow", "DeckGlow"), ("Churn", "Churn"),
                   ("CloudUnderA", "UnderA"), ("CloudUnderB", "UnderB"), ("CloudUnderC", "UnderC")):
        connect(vecs[n], "RGBA", c, pin)
    connect_shadow_distance(mat, attr, c)
    connect(dens, "", c, "Density")
    connect(scalar(mat, "MaxStepDepth", MAX_STEP_DEPTH, -1600, 1400), "", c, "MaxStepDepth")
    cloud_tops(mat, c, 1500)
    # Extinction (per metre) in the subsurface pin; albedo in base colour; height AO; lightning as emission.
    MEL.connect_material_property(c, "Albedo", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(c, "", unreal.MaterialProperty.MP_SUBSURFACE_COLOR)
    MEL.connect_material_property(c, "Emit", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.connect_material_property(c, "AO", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    adv = node(mat, unreal.MaterialExpressionVolumetricAdvancedMaterialOutput, -400, 600)
    cons = node(mat, unreal.MaterialExpressionMultiply, -600, 600)
    connect(c, "Cons", cons, "A")
    connect(dens, "", cons, "B")
    connect(cons, "", adv, "ConservativeDensity")
    # Two-lobe phase (a bright silver lining toward the sun, some back-scatter) and the multiple-scattering approximation
    # that keeps thick cloud white inside instead of dark at the base.
    # Graphics G1: a sharper forward lobe (silver linings), less multiple-scattering brightening (grey, self-shadowed bases),
    # a third octave so thick cloud stays luminous inside, and the ground's bounce lighting the bases.
    for k, v in (("const_phase_g", 0.72), ("const_phase_g2", -0.3), ("const_phase_blend", 0.3), ("const_multi_scattering_contribution", 0.55),
                 ("const_multi_scattering_occlusion", 0.5), ("const_multi_scattering_eccentricity", 0.55), ("multi_scattering_approximation_octave_count", 3),
              # docs/night-clouds/: in colour. Grayscale kept only the red channel of the albedo, extinction and emission:
              # the city glow lit the night deck neutral grey and the storm slate lost its blue. No cost measured on High.
              ("gray_scale_material", False)):
        adv.set_editor_property(k, v)
    for k in ("ground_contribution", "b_ground_contribution"):
        try:
            adv.set_editor_property(k, True)
            break
        except Exception:
            pass
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)


# C2 (the sky cache, Inputs/clouds-trees/plan.md): the far clouds, marched slowly into a panorama a strip at a time
# (ASailingEnvironment::UpdateSkyCache) and drawn by M_SkyDome; the live volumetric clouds draw only the near ones.
# Each texel is a view ray from CacheCam: azimuth from north (u), elevation from CacheEl.y down to CacheEl.x degrees (v).
# The march runs from CacheSplit.x metres (fading in to .y) to CacheMax.x through the cloud slab (CacheMax.yz, metres),
# with CLOUD_CODE's own density at every step, so the shapes are the live clouds' exactly. It stores three numbers, not
# a colour, so the dome lights them now: R the sunlight scattered toward the eye per unit of the sun's illuminance (phase,
# shadow toward the sun, two multiple-scattering octaves), G the sky light per unit of the sky's radiance (the cloud's AO),
# B the transmittance.
CACHE_HEAD = """
float az = UV.x * 6.2831853;
float el = radians(lerp(CacheEl.y, CacheEl.x, UV.y));
float3 dir = float3(cos(el) * cos(az), cos(el) * sin(az), sin(el));
float3 cam = Cam * 0.01;
float t0 = CacheSplit.x, t1 = CacheMax.x;
float slabLo = CacheMax.y, slabHi = CacheMax.z;
// The slab is flat here; the earth's curvature raises its altitude along the ray (t^2 / 2R), so a ray near the horizon
// is cut by the curved slab's top: extend the flat cut by the drop at the far end.
float drop = t1 * t1 / 12742000.0;
if (abs(dir.z) > 1e-4)
{
    float ta = (slabLo - drop - cam.z) / dir.z, tb = (slabHi - cam.z) / dir.z;
    t0 = max(t0, min(ta, tb));
    t1 = min(t1, max(ta, tb));
}
float S = 0.0, Amb = 0.0, Tr = 1.0;
[branch] if (t1 > t0)
{
    const int Steps = int(CacheMax.w);
    float stepLen = (t1 - t0) / Steps;
    // A new jitter every refresh (CacheShadow.y counts them). The game replaces the panorama each refresh (CacheShadow.z 1:
    // blended, the clouds' drift between refreshes stacked into ghosts), so each refresh's grain stays in it; M_SkyDome
    // reads it through a B-spline that softens it (docs/far-cloud-rims/).
    float jit = WHASH((floor(UV * float2(8192.0, 2048.0)) + CacheShadow.y * float2(7.13, 3.71)) + float2(12.9898, 78.233));
    // docs/cache-march/: the shadow shells' jitter is shared by a block of texels, so neighbouring texels' shadow samples
    // read the same places (one per texel cost up to 1.2 ms on High in texture fetches); the dome's spline blends the
    // blocks' edges. Feedback #8: the block is CacheShadow.w texels a side, set by the game from the panorama's size:
    // 2 on High's 4096 x 512 (the 2048 x 256 grid as before), 1 on Ultra's 8192 x 1024 (every texel its own: its old
    // 4 x 4 blocks stood as square patches in the cumulus's shadowed creases and undersides, which the texel-scale
    // spline can't hide). 0 (unset) keeps the fixed 2048 x 256 grid.
    float2 jitGrid = float2(2048.0, 256.0);
    [branch] if (CacheShadow.w > 0.0)
    {
        float2 csz;
        CachePrev.GetDimensions(csz.x, csz.y);
        jitGrid = csz / CacheShadow.w;
    }
    float jitB = WHASH((floor(UV * jitGrid) + CacheShadow.y * float2(7.13, 3.71)) + float2(12.9898, 78.233));
    // pc/clouds-high: on High's 2 x 2 blocks (w 2) each texel's jitter is a linear blend of the four nearest blocks' (by
    // block centres: at w 2 a texel sits a quarter block from its centre, so it takes 3/4 of its own block and 1/4 of the
    // next), which reduces the step at the block edges (the faint squares left after #8) to a blend while neighbouring
    // texels still read nearly the same shadow places (the fetches stay coherent: per texel cost up to 1.2 ms on the Mac's
    // High). The azimuth wraps (the dome reads the panorama with TA_Wrap), so the north seam blends like any other edge.
    // Ultra (w 1) and the old fixed grid (w 0, measuring) are unchanged.
    [branch] if (CacheShadow.w > 1.5)
    {
        float2 g = UV * jitGrid - 0.5;
        float2 c = floor(g), f = g - c;
        float2 s = CacheShadow.y * float2(7.13, 3.71);
        float c0 = c.x - jitGrid.x * floor(c.x / jitGrid.x), c1 = c0 + 1.0;
        c1 -= c1 >= jitGrid.x ? jitGrid.x : 0.0;
        float h00 = WHASH((float2(c0, c.y) + s) + float2(12.9898, 78.233));
        float h10 = WHASH((float2(c1, c.y) + s) + float2(12.9898, 78.233));
        float h01 = WHASH((float2(c0, c.y + 1.0) + s) + float2(12.9898, 78.233));
        float h11 = WHASH((float2(c1, c.y + 1.0) + s) + float2(12.9898, 78.233));
        jitB = lerp(lerp(h00, h10, f.x), lerp(h01, h11, f.x), f.y);
    }
    float cosT = dot(dir, SunDir.xyz);
    float g1 = 0.72, g2 = -0.3;
    // Adaptive: coarse steps through clear air; on meeting cloud, one step back and then steps six times finer (a cloud
    // a kilometre deep got two or three coarse samples, and its sunlit skin was never resolved); back to coarse after
    // eight empty fine steps. At most twice Steps samples.
    float t = t0 + jit * stepLen;
    float fineLeft = 0.0;
    float empty = 0.0;
    [loop] for (int i = 0; i < 2 * Steps; i++)
    {
        if (Tr < 0.01 || t > t1) break;
        float h = fineLeft > 0.0 ? stepLen / 6.0 : stepLen;
        float3 P = (cam + dir * t) * 100.0;
        float Alt = (cam.z + dir.z * t + t * t / 12742000.0) * 100.0;
        float dens = 0.0, ao = 1.0, alb = 0.95;
        {
            float3 Albedo; float3 Emit; float Cons; float AO;
"""
CACHE_SHADOW = """
        }
        dens *= smoothstep(CacheSplit.x, CacheSplit.y, t);
        if (fineLeft <= 0.0 && dens > 1e-6 && i > 0)
        {
            t = max(t - stepLen, t0) + stepLen / 6.0;
            fineLeft = 1.0;
            empty = 0.0;
            continue;
        }
        empty = dens > 1e-6 ? 0.0 : empty + 1.0;
        if (fineLeft > 0.0 && empty >= 8.0) fineLeft = 0.0;
        [branch] if (dens > 1e-6)
        {
            // Toward the sun: five steps doubling from 50 m (50, 100, 200, 400, 800: 1.55 km), so the skin's shading
            // resolves and the far side of the cloud still counts.
            float tau = 0.0;
            float sOff = 0.0;
            [loop] for (int k = 1; k <= 5; k++)
            {
                float sStep = 50.0 * exp2(k - 1);
                // docs/cache-march/: each shell jittered over the middle half of its step by its block's jitter. At the
                // steps' middles every texel's shadow samples fell on the same five shells round the cloud (25, 100, 250,
                // 550, 1150 m), and the sunlit term changed in terraces along them: the far cumulus's blocks and pillars
                // (sharp on Ultra's finer panorama). Jittered, the shells' edges become a texel's grain, which the dome's
                // spline averages (over the whole step the grain showed; over half, neither does).
                float sAt = sOff + (0.25 + 0.5 * frac(jitB + 0.618034 * k)) * sStep;
                sOff += sStep;
                float3 P = (cam + dir * t + SunDir.xyz * sAt) * 100.0;
                float Alt = (cam.z + dir.z * t + SunDir.z * sAt + t * t / 12742000.0) * 100.0;
                float sd = 0.0;
                {
                    float3 Albedo; float3 Emit; float Cons; float AO;
"""
CACHE_TAIL = """
                }
                tau += sd * sStep;
            }
            float sunT = 0.0;
            [unroll] for (int o = 0; o < 3; o++)
            {
                float a = pow(0.5, o), gs = pow(0.5, o);
                float ga = g1 * gs, gb = g2 * gs;
                float hga = (1.0 - ga * ga) / (12.566371 * pow(1.0 + ga * ga - 2.0 * ga * cosT, 1.5));
                float hgb = (1.0 - gb * gb) / (12.566371 * pow(1.0 + gb * gb - 2.0 * gb * cosT, 1.5));
                sunT += a * lerp(hga, hgb, 0.3) * exp(-tau * a);
            }
            float dT = exp(-dens * h);
            S += Tr * (1.0 - dT) * alb * sunT;
            Amb += Tr * (1.0 - dT) * alb * ao;
            Tr *= dT;
        }
        t += h;
    }
}
// Blended with the previous panorama (CacheShadow.z of the new one: 1 = replace).
float3 prev = CachePrev.SampleLevel(CachePrevSampler, UV, 0).rgb;
return lerp(prev, float3(S, Amb, Tr), CacheShadow.z);
"""


def cache_code(under=True):
    """CACHE_HEAD, CLOUD_CODE as the step's density, CACHE_SHADOW, CLOUD_CODE again as the shadow ray's, CACHE_TAIL."""
    # (The cache keeps no emission: the far clouds' city glow is added where M_SkyDome composites them.)
    # (Nor a deck's glow: under a closed deck the cache steps aside, bClosedDeck.)
    # (Nor the churn's motion, docs/sky-churn/: the panorama has no time term; its underside lumps are the still ones.)
    # docs/storm-underside/: nor the underside: the field fades out by the split (CacheSplit.x), so the cache's copy is 0
    # (its darkening alone drew a band at the horizon, Dec 12). The block stays compiled in for the shared code's sake.
    body = "float4 GlowLum = 0.0; float4 GlowA = 0.0; float4 GlowB = 0.0; float4 DeckGlow = 0.0; float4 Churn = 0.0;\n" + cloud_code(False, under, "max(stepM, h)")
    ao_v = "ao = AO;"
    view = "float ShadowD = 0.0;\n" + body.replace("return d * Density;", "dens = d * Density; " + ao_v + " alb = dot(Albedo, float3(0.3, 0.59, 0.11));")
    shadow = "float ShadowD = 1.0;\n" + body.replace("return d * Density;", "sd = d * Density;")
    return HASH12_HLSL + CACHE_HEAD + view + CACHE_SHADOW + shadow + CACHE_TAIL


def build_sky_env_probe():
    """M_SkyEnvProbe (docs/sky-lower-hemisphere): in a 2x1 target that ASailingEnvironment reads back, the sky light's cube
    sampled straight up at full roughness (the sky's cosine-weighted mean radiance, its irradiance over pi) and the sun's
    horizontal illuminance at the water, to set the sky light's lower hemisphere to what the water reflects and scatters up."""
    mat = new_material("M_SkyEnvProbe")
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    env = node(mat, unreal.MaterialExpressionSkyLightEnvMapSample, -700, 0)
    connect(node(mat, unreal.MaterialExpressionConstant3Vector, -1000, 0, constant=unreal.LinearColor(0, 0, 1, 0)), "", env, "Direction")
    connect(node(mat, unreal.MaterialExpressionConstant, -1000, 100, r=1.0), "", env, "Roughness")
    # The second texel: the sun's illuminance on the horizontal water (the scene sun, already dimmed by the clouds, through
    # the atmosphere), for the body's upwelling of sunlight; the same units as the sky's.
    ill = node(mat, unreal.MaterialExpressionSkyAtmosphereLightIlluminance, -700, 200)
    connect(MEL.create_material_expression(mat, unreal.MaterialExpressionCameraPositionWS, -1000, 200), "", ill, "World Position")
    sun_dir = node(mat, unreal.MaterialExpressionSkyAtmosphereLightDirection, -700, 350)
    pick = custom(mat, "return UV.x < 0.5 ? Env : Ill * max(Dir.z, 0.0);", ["UV", "Env", "Ill", "Dir"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -350, 100)
    connect(node(mat, unreal.MaterialExpressionTextureCoordinate, -700, -150), "", pick, "UV")
    connect(env, "", pick, "Env")
    connect(ill, "", pick, "Ill")
    connect(sun_dir, "", pick, "Dir")
    MEL.connect_material_property(pick, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)


def build_cloud_cache():
    """M_CloudCache and its variant without the underside (CACHE_VARIANTS)."""
    for name, under in CACHE_VARIANTS:
        build_cloud_cache_variant(name, under)


def build_cloud_cache_variant(name, under):
    """M_CloudCache (C2): the far clouds' panorama, drawn to a render target a strip at a time (see CACHE_HEAD)."""
    mat = new_material(name)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    uv = node(mat, unreal.MaterialExpressionTextureCoordinate, -1600, -200)
    linear = linear_default()
    wx = node(mat, unreal.MaterialExpressionTextureObjectParameter, -1600, 200, parameter_name="WeatherMap", texture=linear,
              sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    tex = {n: node(mat, unreal.MaterialExpressionTextureObjectParameter, -1600, 350 + 60 * i, parameter_name=n,
                   texture=unreal.load_asset(f"/Game/Materials/Clouds/T_Cloud{n}"))
           for i, n in enumerate(("Shape", "Detail", "Curl", "Billow"))}
    vecs = {n: vector(mat, n, d, -1600, 500 + 90 * i) for i, (n, d) in enumerate((
        ("WeatherRect", (-32000, -32000, 64000, 0)), ("LayerCumulus", (0.3, 1.4, 2.6, 1)), ("LayerStratus", (0, 0.9, 1.6, 0.8)),
        ("LayerCirrus", (0, 8.5, 10, 0.25)), ("FrontA", (0, 0, 1, 0)), ("FrontB", (0, 0, 0, 0)), ("Flash", (0, 0, 0, 0)),
        ("Drift", (0, 0, 0, 0)), ("LayerExtinction", CLOUD_EXT), ("Tracer", (0, 80, 15, 50)), ("TracerShadow", (4, 10, 0, 0)),
        ("SunLum", (0, 0, 0, 0)), ("SunDir", (0, 0, 1, 0)), ("CacheSplit", (4500, 5000, 0, 0)), ("CacheCam", (0, 0, 0, 0)),
        ("CacheEl", (-3, 33, 0, 0)), ("CacheMax", (40000, 1000, 3000, 48)), ("CacheShadow", (300, 0, 0, 0)),
        ("CloudUnderA", UNDER["A"]), ("CloudUnderB", UNDER["B"]), ("CloudUnderC", UNDER["C"])))}   # docs/storm-underside/
    dens = scalar(mat, "CloudDensity", 0.02, -1600, 2400)
    wxtop = node(mat, unreal.MaterialExpressionTextureObjectParameter, -1600, 260, parameter_name="CumulusTop", texture=linear,
                 sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    c = custom(mat, cache_code(under), ["UV", "Cam", "Wx", "WxTop", "Shape", "Detail", "Curl", "Billow", "WRect", "Cu", "St", "Ci", "FrontA", "FrontB", "Flash", "Drift",
                                   "Density", "Ext", "Tracer", "Shadow", "MaxStepDepth", "SunLum", "SunDir", "CacheSplit", "CacheEl", "CacheMax", "CacheShadow", "CachePrev", "FootFloor", "EdgeTop", "Billow2", "CapFloor", "UnderOn", "UnderA", "UnderB", "UnderC"],
               unreal.CustomMaterialOutputType.CMOT_FLOAT3, -900, 300)
    connect(uv, "", c, "UV")
    connect(vecs["CacheCam"], "RGBA", c, "Cam")
    connect(wxtop, "", c, "WxTop")
    connect(node(mat, unreal.MaterialExpressionTextureObjectParameter, -1600, 2600, parameter_name="CachePrev", texture=linear,
                 sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR), "", c, "CachePrev")
    connect(wx, "", c, "Wx")
    for n, t in tex.items():
        connect(t, "", c, n)
    for n, pin in (("WeatherRect", "WRect"), ("LayerCumulus", "Cu"), ("LayerStratus", "St"), ("LayerCirrus", "Ci"), ("FrontA", "FrontA"),
                   ("FrontB", "FrontB"), ("Flash", "Flash"), ("Drift", "Drift"), ("LayerExtinction", "Ext"), ("Tracer", "Tracer"), ("TracerShadow", "Shadow"),
                   ("SunLum", "SunLum"), ("SunDir", "SunDir"), ("CacheSplit", "CacheSplit"), ("CacheEl", "CacheEl"), ("CacheMax", "CacheMax"),
                   ("CacheShadow", "CacheShadow"), ("CloudUnderA", "UnderA"), ("CloudUnderB", "UnderB"), ("CloudUnderC", "UnderC")):
        connect(vecs[n], "RGBA", c, pin)
    connect(dens, "", c, "Density")
    connect(scalar(mat, "MaxStepDepth", MAX_STEP_DEPTH, -1600, 2500), "", c, "MaxStepDepth")
    cloud_tops(mat, c, 2600)
    MEL.connect_material_property(c, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)


# docs/sky-churn/ (storm plan rank 2): scud, the ragged low cloud racing under a storm's deck or in a gale. One camera-facing
# card each (ASailingEnvironment::UpdateStormSky places them from StormSky.h: Medium 8, High 24, Ultra 40), lit like the
# rain curtains (the sun through the deck per card, the sky light, the lightning). Cards have no march, so no grain rule
# binds them; the noise is still filtered by the pixel's footprint (SampleLevel by distance: a card turns every frame).
SCUD_CODE = """
float2 c = UV * 2.0 - 1.0;
float2 m = float2(UV.x * SizeX, UV.y * SizeY);      // m across and down the card
float dist = max(distance(WP, Cam) * 0.01, 1.0);    // m
float pix = dist * 0.0011;                          // m a pixel covers there (1080 rows over about 70 deg)
// Torn low cloud streaming with the wind (Mac stills Dec 5: cut 1 faint smudges, cut 2 smooth ovals, cut 3 round lobed
// "leopard spots"). The billows are stretched about seven to one along the card (its x is level, across the wind's way
// past the camera: the streaks lie along it), one octave at 2.3x adds the ragged variation, one detail layer frays the
// edges into fibres; the edge is cut gently (SCUD_EDGE) so the shreds thin into the deck behind. Each layer boils slowly
// through its third axis (Phase, s: 4 and 9 whole tiles every 1000 s, where the C++ wraps it) from the card's own seed.
// Mips follow the pixel's footprint against each texture's finer axis (no shimmer across the streaks).
// Cut 4 read as scud but a little combed up close (Mac, Dec 5: strands parallel and alike in length), so each band of
// the card gets its own slant (up to about 3 deg, shearing about the card's middle) and its own stretch (0.6x to 1.4x the
// streak length), from sines of the height 120 and 170 m long (a card is 120-300 m tall: two or three bands). The slant's
// change with height stays under 1 across a 900 m card (450 x 0.035 x 0.052 = 0.82), so the shear never folds the noise.
float tilt = sin(m.y * 0.052 + Seed * 6.28) * 0.035 + (Seed - 0.5) * 0.03;
float stretch = 1.0 + 0.4 * sin(m.y * 0.037 + Seed * 9.1);
m = float2((m.x - SizeX * 0.5) * stretch, m.y + (m.x - SizeX * 0.5) * tilt);
float3 q = float3(m.x * 0.0005, m.y * 0.0035, Seed * 5.17 + Phase * 0.004);
float bm = clamp(log2(pix / 2.2), 0.0, 6.0);
float b = Billow.SampleLevel(BillowSampler, q, bm).r;
float b2 = Billow.SampleLevel(BillowSampler, q * float3(2.3, 2.3, 1.0) + float3(0.37, 0.61, 0.0), min(bm + 1.2, 6.0)).r;
float3 dq = float3(m.x * 0.0015, m.y * 0.012, Seed * 3.31 + Phase * 0.009);
float h = Detail.SampleLevel(DetailSampler, dq, clamp(log2(pix / 1.3), 0.0, 5.0)).r;
float oval = 1.0 - smoothstep(0.15, 1.0, length(c * float2(1.0, 1.6)));
float shape = (b - 0.72) * 3.0 + (b2 - 0.75) * 1.2 + oval * 1.0 - 0.45;
float dens = saturate((shape - (1.0 - h) * 0.8 * (1.0 - 0.3 * oval)) * SCUD_EDGE);
dens *= lerp(0.5, 1.0, b2);
// Not on top of the camera (a card that size seen from under 150 m is a grey wall), and soft at the card's own edge.
float nearF = smoothstep(150.0, 400.0, dist);
float edge = smoothstep(1.0, 0.85, max(abs(c.x), abs(c.y)));
return saturate(Amount * dens * nearF * edge * SCUD_OPACITY);
"""
# The densest a card gets (its core) and its colour: storm scud is darker than the deck above it (wet, in the deck's shade).
SCUD = dict(Opacity=0.85, Edge=1.3, Color=(0.26, 0.26, 0.26, 1))   # the shelf's grey, not bluer (pasted-on look)


def build_scud():
    """M_Scud (docs/sky-churn/): the scud cards, lit translucent, instanced (per instance: amount, seed, width and height in
    metres, the sun through the deck)."""
    mat = new_material("M_Scud")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    inputs = {"UV": node(mat, unreal.MaterialExpressionTextureCoordinate, -900, 0),
              "WP": node(mat, unreal.MaterialExpressionWorldPosition, -900, 100),
              "Cam": node(mat, unreal.MaterialExpressionCameraPositionWS, -900, 200),
              "Phase": scalar(mat, "ScudPhase", 0.0, -900, 300)}
    for k, name in enumerate(("Amount", "Seed", "SizeX", "SizeY")):
        inputs[name] = node(mat, unreal.MaterialExpressionPerInstanceCustomData, -900, 400 + 100 * k, data_index=k,
                            const_default_value=(500.0 if k >= 2 else 0.0))
    for k, n in enumerate(("Billow", "Detail")):
        inputs[n] = node(mat, unreal.MaterialExpressionTextureObjectParameter, -900, 800 + 60 * k, parameter_name=n,
                         texture=unreal.load_asset(f"/Game/Materials/Clouds/T_Cloud{n}"))
    c = custom(mat, SCUD_CODE.replace("SCUD_OPACITY", repr(float(SCUD["Opacity"]))).replace("SCUD_EDGE", repr(float(SCUD["Edge"]))), list(inputs.keys()),
               unreal.CustomMaterialOutputType.CMOT_FLOAT1, -500, 200)
    for name, n in inputs.items():
        connect(n, "", c, name)
    color = vector(mat, "ScudColor", SCUD["Color"], -700, 0)
    # As the rain curtains: lit by its share of the sun through the deck (the 5th float), a fifth of it in full shade.
    shade = node(mat, unreal.MaterialExpressionPerInstanceCustomData, -900, 1000, data_index=4, const_default_value=1.0)
    lit = node(mat, unreal.MaterialExpressionLinearInterpolate, -500, 0, const_a=0.2, const_b=1.0)
    connect(shade, "", lit, "Alpha")
    tinted = node(mat, unreal.MaterialExpressionMultiply, -350, 0)
    connect(color, "", tinted, "A")
    connect(lit, "", tinted, "B")
    rough = node(mat, unreal.MaterialExpressionConstant, -500, 450, r=1.0)
    MEL.connect_material_property(tinted, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.connect_material_property(c, "", unreal.MaterialProperty.MP_OPACITY)
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)


SKY_CODE = """
// Visual V5: the sky dome (Medium and High). The atmosphere's own sky, plus: the sun's disc with limb darkening; the
// night sky (stars and the Milky Way placed for the date, the time and the lake's latitude); the moon with its phase and
// the dark limb in earthshine; and the cirrus layer from the weather map, a thin sheet 9 km up.
float3 dir = -CamVec;
float3 col = ViewLum;
// The sun: limb darkening (Eddington, u = 0.6), normalised so the disc's total light is unchanged.
float cosT = dot(dir, SunDir);
float th = acos(clamp(cosT, -1.0, 1.0));
float mu = sqrt(saturate(1.0 - (th / 0.00467) * (th / 0.00467)));
col += SunDisk * (1.0 - 0.6 * (1.0 - mu)) / 0.8;
float up = saturate(dir.z * 10.0 + 0.05);
// Cirrus: where the view ray meets a sheet 9 km up, the weather map's cirrus channel (in the clouds' drifting frame),
// drawn out in streaks; whiter than the sky around it, bright near the sun (forward scattering).
float cirrus = 0.0;
[branch] if (Cirrus.x > 0.0 && dir.z > 0.02)
{
    float t = (9000.0 - CamPos.z * 0.01) / dir.z;
    float2 hit = CamPos.xy * 0.01 + dir.xy * t - Cirrus.yz;
    float2 cuv = (hit - WRect.xy) / WRect.z;
    float c = Wx.SampleLevel(WxSampler, float2(cuv.y, cuv.x), 0).b;
    float2 wd = normalize(Cirrus.yz + float2(1e-3, 0.0));
    float a = dot(hit, wd), b = dot(hit, float2(-wd.y, wd.x));
    // Graphics G5: fibres from value noise stretched along the wind (four octaves, no fixed period). The sine streaks
    // before read as brush strokes in the blind test. The fine octaves fade with distance, where they would shimmer.
    // Only where the map has cirrus (most of a sky has none), three octaves (a fourth faded out at distance anyway).
    float fib = 0.0;
    [branch] if (c > 0.005)
    {
    float2 q = float2(a * 0.00012, b * 0.0011);
    float amp = 0.5;
    float far = saturate(t / 40000.0);
    [unroll] for (int o = 0; o < 3; o++)
    {
        float2 ci = floor(q), cf = frac(q);
        float2 u = cf * cf * (3.0 - 2.0 * cf);
        float h00 = WHASH((ci) + float2(127.1, 311.7));
        float h10 = WHASH((ci + float2(1.0, 0.0)) + float2(127.1, 311.7));
        float h01 = WHASH((ci + float2(0.0, 1.0)) + float2(127.1, 311.7));
        float h11 = WHASH((ci + float2(1.0, 1.0)) + float2(127.1, 311.7));
        float nv = lerp(lerp(h00, h10, u.x), lerp(h01, h11, u.x), u.y);
        fib += amp * nv * (o < 2 ? 1.0 : 1.0 - far);
        q = float2(q.x * 2.03 + 3.1, q.y * 2.11 - 1.7);
        amp *= 0.5;
    }
    fib *= 1.071;   // the three octaves' sum to the four's range
    }
    float streak = saturate((fib - 0.32) * 2.2);
    streak *= streak;
    cirrus = c * streak * saturate(1.0 - t / 60000.0) * Cirrus.w;
    float lum = dot(ViewLum, float3(0.3, 0.59, 0.11));
    col = lerp(col, float3(lum, lum, lum) * 2.2 * (1.0 + 2.5 * pow(saturate(cosT), 12.0)), cirrus * 0.45);
}
// The night sky, in equatorial coordinates.
[branch] if (Night.x > 0.0)
{
    float3 e = float3(dot(dir, Rot0.xyz), dot(dir, Rot1.xyz), dot(dir, Rot2.xyz));
    float dec = asin(clamp(e.z, -1.0, 1.0));
    float ra = atan2(e.y, e.x);
    float2 g = float2(ra * cos(dec), dec) / 0.006;
    float2 cid = floor(g);
    float2 f = frac(g);
    float h = WHASH((cid) + float2(127.1, 311.7));
    float h2 = WHASH((cid) + float2(269.5, 183.3));
    float star = 0.0;
    if (h > 0.82)
    {
        float mag = pow(frac(h * 91.3), 7.0);
        float2 c2 = float2(frac(h * 13.7), h2) * 0.6 + 0.2;
        float d2 = dot(f - c2, f - c2);
        star = (0.03 + 4.0 * mag) * exp(-d2 * 350.0) * (0.75 + 0.25 * sin(Night.w * (3.0 + h2 * 7.0) + h * 40.0));
    }
    // The Milky Way: galactic latitude and longitude from the equatorial direction (IAU J2000 rotation).
    float3 gal = float3(dot(e, float3(-0.0548756, -0.8734371, -0.4838350)), dot(e, float3(0.4941094, -0.4448296, 0.7469822)),
                        dot(e, float3(-0.8676661, -0.1980764, 0.4559838)));
    float b = asin(clamp(gal.z, -1.0, 1.0));
    float l = atan2(gal.y, gal.x);
    float band = exp(-b * b / 0.035) * (0.4 + 0.6 * pow(0.5 + 0.5 * cos(l), 2.0));
    float rift = 1.0 - 0.45 * exp(-pow((b - 0.03 * sin(l * 3.0)) / 0.04, 2.0)) * (0.6 + 0.4 * sin(l * 4.0 + 1.3)); // the Great Rift's dust lane
    float mw = band * rift;
    col += (float3(1.0, 0.97, 0.93) * star + float3(0.8, 0.85, 1.0) * mw * 0.12) * Night.x * up * (1.0 - cirrus);
}
// Light pollution (Visual V6; Wide World Rendering PR 3: up to four domes from the world's cities). GlowA/GlowB hold
// (azimuth in the map frame, strength) pairs, brightest first; Night.y is their sum. Each dome is brightest on the
// horizon toward its city, with a fainter glow all round.
[branch] if (Night.y > 0.0)
{
    float az = atan2(dir.y, dir.x);
    float h = max(dir.z, 0.0);
    // docs/night-clouds/: hugging the horizon (half by 4 deg, 6% at 15, under 1% past 25): at exp(-7 h) the dome stood
    // 30 deg deep and the whole low sky glowed beige behind the clouds.
    float lift = exp(-h * 11.0) * saturate(dir.z * 30.0 + 1.0);
    float4 domes[2] = { GlowA, GlowB };
    float glow = 0.0;
    [unroll] for (int k = 0; k < 4; ++k)
    {
        float2 d = (k % 2 == 0) ? domes[k / 2].xy : domes[k / 2].zw;
        float da = abs(atan2(sin(az - d.x), cos(az - d.x)));
        glow += d.y * (0.12 + 1.6 * exp(-da * da / 0.5));
    }
    col += float3(1.0, 0.70, 0.42) * glow * lift;
}
// The moon: lit by the sun (its phase), the dark part faintly lit by the earth.
float cm = dot(dir, MoonDir.xyz);
[branch] if (MoonDir.w > 0.0 && cm > 0.99997)
{
    float3 mx = normalize(cross(MoonDir.xyz, float3(0.0, 0.0, 1.0)));
    float3 my = cross(mx, MoonDir.xyz);
    float2 uv = float2(dot(dir, mx), dot(dir, my)) / 0.0045;
    float rr = dot(uv, uv);
    if (rr < 1.0)
    {
        float3 n = uv.x * mx + uv.y * my - sqrt(1.0 - rr) * MoonDir.xyz;
        float lit = saturate(dot(n, SunTrue.xyz));
        float maria = 0.82 + 0.18 * sin(uv.x * 5.0 + 1.0) * sin(uv.y * 4.0 + 2.0 + uv.x * 3.0);
        col += MoonDir.w * (lit + SunTrue.w) * maria * saturate(dir.z * 6.0 + 0.2);
    }
}
// Wide World Rendering PR 4, band D: the mountains past the far ring (ASailingEnvironment::UpdateSkyline: per azimuth
// the highest elevation angle, R, and its distance in km, G). Below that angle the land stands in front of the sky, the
// sun, the stars and the city glow, darker than the sky behind it by its contrast through the haze (Koschmieder:
// exp(-3.912 d / V), SkylineP.y the visibility in km).
[branch] if (SkylineP.x > 0.0 && dir.z > -0.05)
{
    float az = atan2(dir.y, dir.x);
    float2 ridge = Skyline.SampleLevel(SkylineSampler, float2(az / 6.2831853 + (az < 0.0 ? 1.0 : 0.0), 0.5), 0).rg;
    float el = asin(clamp(dir.z, -1.0, 1.0));
    [branch] if (ridge.y > 0.0 && el < ridge.x)
    {
        float contrast = exp(-3.912 * ridge.y / max(SkylineP.y, 0.5));
        col = lerp(col, col * 0.42, contrast);
    }
}
// C2: the far clouds from the sky cache (M_CloudCache), in front of all of the above. The panorama holds, per direction,
// the sunlight scattered (R, per unit of the sun's illuminance: pi x SunLum), the sky light scattered (G, per unit of the
// sky's radiance, the sky toward that direction standing in for all of it) and the transmittance (B); old and new
// panoramas cross-fade over half a second after each refresh.
[branch] if (CacheP.x > 0.0)
{
    float el = degrees(asin(clamp(dir.z, -1.0, 1.0)));
    float v = (CacheP.w - el) / (CacheP.w - CacheP.z);
    [branch] if (v > 0.0 && v < 1.0)
    {
        float2 cuv = float2(frac(atan2(dir.y, dir.x) / 6.2831853 + 1.0), v);
        // docs/far-cloud-rims/: read through a cubic B-spline (four bilinear fetches each, Sigg and Hadwiger 2005), not
        // bilinear. A low sun's bright rims are a texel or two wide in the panorama (about 1.6 px a texel at 80 deg across
        // 1440 px), and bilinear drew them in steps along the texel grid; each refresh's march jitter is kept, not blended
        // (blended, the drift between refreshes stacked into ghosts), and showed as single bright texels along the rims.
        // The spline is smooth to its second derivative and averages each texel with its neighbours.
        float3 s;
        {
            // pc/ultra-sky-cache: the panorama's own size (4096 x 512, Ultra's 8192 x 1024).
            float2 tsz;
            CacheNew.GetDimensions(tsz.x, tsz.y);
            // docs/cache-march/: the spline's knots never finer than what the march resolves at the clouds' distance. A
            // texel is one jittered march, and the march holds nothing finer than its step (35 m inside a cloud on Ultra);
            // nearer than about 23 km (above 3 deg over a 1.2 km base) that is two of Ultra's texels, and read texel by
            // texel the cumulus's steep edges and self-shadowed creases stood as blocks and pillars at 3-10 km (High's
            // 4096 texels hid them). Below 1.5 deg, where Ultra's panorama draws the small far cumulus, every texel.
            tsz /= 1.0 + smoothstep(1.5, 3.0, el) * saturate(tsz.x / 4096.0 - 1.0);
            float2 x = cuv * tsz - 0.5;
            float2 i = floor(x), f = x - i;
            float2 f2 = f * f, f3 = f2 * f;
            float2 w0 = (1.0 - 3.0 * f + 3.0 * f2 - f3) / 6.0, w1 = (4.0 - 6.0 * f2 + 3.0 * f3) / 6.0;
            float2 w2 = (1.0 + 3.0 * f + 3.0 * f2 - 3.0 * f3) / 6.0, w3 = f3 / 6.0;
            float2 g0 = w0 + w1, g1 = w2 + w3;
            float2 t0 = (i - 0.5 + w1 / max(g0, 1e-6)) / tsz, t1 = (i + 1.5 + w3 / max(g1, 1e-6)) / tsz;
            t0.y = clamp(t0.y, 0.5 / tsz.y, 1.0 - 0.5 / tsz.y); t1.y = clamp(t1.y, 0.5 / tsz.y, 1.0 - 0.5 / tsz.y);
            #define CACHE_BS(T_, S_) (g0.x * (g0.y * T_.SampleLevel(S_, float2(t0.x, t0.y), 0).rgb + g1.y * T_.SampleLevel(S_, float2(t0.x, t1.y), 0).rgb) \
                + g1.x * (g0.y * T_.SampleLevel(S_, float2(t1.x, t0.y), 0).rgb + g1.y * T_.SampleLevel(S_, float2(t1.x, t1.y), 0).rgb))
            s = lerp(CACHE_BS(CacheOld, CacheOldSampler), CACHE_BS(CacheNew, CacheNewSampler), CacheP.y);
            #undef CACHE_BS
        }
        // The sun's light on the clouds is the atmosphere's own (SunIll: its illuminance at the clouds' height, reddened
        // through the air as the live clouds see it). The sky light comes from the whole sky and the ground under it,
        // not the blue patch behind the cloud: the sky's brightness, a quarter of it in the sun's colour (the warm bounce
        // the live clouds' ground term gives; at half, the far clouds read warmer than the live ones). CacheSun.x and .w
        // scale the two (matched per tier to the live clouds at the seam).
        float skyL = dot(ViewLum, float3(0.3, 0.59, 0.11));
        float sunL = max(dot(SunIll, float3(0.3, 0.59, 0.11)), 1e-4);
        // Its colour is the scene's sky light's (SkyEnv: the sky light's cube, sampled overhead and rough): beige late in
        // the day, blue at noon, as the live clouds' shaded sides are; its brightness stays the sky's toward the view
        // (what the scales were matched against).
        float envL = max(dot(SkyEnv, float3(0.3, 0.59, 0.11)), 1e-5);
        // Fitted to the live clouds at two sun heights (lake-towers, sun 25 degrees: beige shaded sides; Texas City, 45
        // degrees: blue ones): as the sun climbs, the shaded sides take the blue sky's colour (ViewLum's) more than the
        // sky light's; and both terms less (the sun x1.09 at 25 degrees to x0.86 at 45, the sky x1.04 to x0.72: the midday
        // sky is bright, and the cache read 16% brighter than the live clouds there).
        float hi = saturate((SunDir.z - 0.42) / 0.29);
        float3 skyCol = lerp(SkyEnv / envL, ViewLum / max(skyL, 1e-5), hi);
        // Realism audit 2 (docs/low-sun-sky/): with the sun low, the sky toward the view is the horizon's glow, far brighter
        // than the sky the cloud sees overhead; as the ambient's brightness it lit every far cloud toward a sunset as white as
        // at noon, where photos show them dark against the glow. Below 25 degrees the brightness is capped at a multiple of
        // the sky light overhead (SkyEnv), fully by 3 degrees: LOW_SUN_AMB_CAP 0.8 (1.5 still left them pale against the glow).
        float lowSun = 1.0 - smoothstep(0.05, 0.42, SunDir.z);
        float ambL = lerp(skyL, min(skyL, LOW_SUN_AMB_CAP * envL), lowSun);
        float3 amb = ambL * lerp(float3(1.0, 1.0, 1.0), skyCol, 0.85) * lerp(1.04, 0.72, hi);
        // The live clouds' grey-scale scattering keeps less of the sun's colour than the raw illuminance: 30% toward grey.
        float3 sunC = lerp(float3(sunL, sunL, sunL), SunIll, 0.7) * lerp(1.09, 0.86, hi);
        col = col * s.b + s.r * CacheSun.x * sunC + s.g * CacheSun.w * amb;
        // docs/night-clouds/: at night the far clouds are lit from below by the towns too (CLOUD_CODE's glow): seen
        // from far off it is their bases that show, so their opacity times the base's glow toward that azimuth.
        [branch] if (Night.y > 0.0)
        {
            float gAz = atan2(dir.y, dir.x);
            //@GLOW_TOWARD@
            // Shaped by the cache's own height shade (G over the opacity: the mean ambient occlusion along the ray, lowest
            // under the bases): bases and the near sides of cells glow, their upper parts less.
            float op = 1.0 - s.b;
            float aoMean = saturate(s.g / max(0.95 * op, 1e-4));
            float shape = saturate((1.15 - aoMean) * 2.5);
            col += op * shape * float3(1.0, 0.70, 0.42) * (Night.y * CloudGlow * gToward);   // CloudGlow: kCloudGlow
        }
    }
}
return col;
"""


def build_sky_dome():
    """M_SkyDome (Visual V5, Medium and High): the sky behind everything (a sky material: clouds and fog draw over it)."""
    mat = new_material("M_SkyDome")
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("is_sky", True)
    camvec = node(mat, unreal.MaterialExpressionCameraVectorWS, -1400, 0)
    campos = node(mat, unreal.MaterialExpressionCameraPositionWS, -1400, 100)
    view_lum = node(mat, unreal.MaterialExpressionSkyAtmosphereViewLuminance, -1400, 200)
    sun_dir = node(mat, unreal.MaterialExpressionSkyAtmosphereLightDirection, -1400, 300)
    sun_disk = node(mat, unreal.MaterialExpressionSkyAtmosphereLightDiskLuminance, -1400, 400)
    linear = linear_default()
    wx = node(mat, unreal.MaterialExpressionTextureObjectParameter, -1400, 500, parameter_name="WeatherMap", texture=linear,
              sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    vecs = {n: vector(mat, n, d, -1400, 650 + 90 * i) for i, (n, d) in enumerate((
        ("WeatherRect", (-32000, -32000, 64000, 0)), ("CirrusParams", (0, 0, 0, 0)), ("NightParams", (0, 0, 0, 0)), ("StarRot0", (1, 0, 0, 0)),
        ("StarRot1", (0, 1, 0, 0)), ("StarRot2", (0, 0, 1, 0)), ("MoonDir", (0, 0, 1, 0)), ("SunTrue", (0, 0, 1, 0)),
        ("CacheParams", (0, 1, -3, 33)), ("CacheSun", (0, 0, 0, 1)), ("GlowDomesA", (0, 0, 0, 0)), ("GlowDomesB", (0, 0, 0, 0)),
        ("SkylineP", (0, 25, 0, 0))))}
    sky_ridge = node(mat, unreal.MaterialExpressionTextureObjectParameter, -1400, 2200, parameter_name="Skyline", texture=linear,
                     sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    # C2: the sky cache's two panoramas (ASailingEnvironment::UpdateSkyCache sets them).
    cache = {n: node(mat, unreal.MaterialExpressionTextureObjectParameter, -1400, 1500 + 80 * i, parameter_name=n, texture=linear,
                     sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR) for i, n in enumerate(("CacheOld", "CacheNew"))}
    c = custom(mat, HASH12_HLSL + SKY_CODE.replace("//@GLOW_TOWARD@", GLOW_TOWARD).replace("LOW_SUN_AMB_CAP", os.environ.get("LOW_SUN_AMB_CAP", "0.8")), ["CamVec", "CamPos", "ViewLum", "SunDir", "SunDisk", "Wx", "WRect", "Cirrus", "Night", "Rot0", "Rot1", "Rot2", "MoonDir", "SunTrue",
                               "CacheOld", "CacheNew", "CacheP", "CacheSun", "SunIll", "SkyEnv", "GlowA", "GlowB", "Skyline", "SkylineP", "CloudGlow"],
               unreal.CustomMaterialOutputType.CMOT_FLOAT3, -800, 300)
    connect(scalar(mat, "CloudGlow", 1.0, -1400, 2300), "", c, "CloudGlow")   # docs/night-clouds/: kCloudGlow
    for n, t in cache.items():
        connect(t, "", c, n)
    connect(sky_ridge, "", c, "Skyline")
    # C2: the sun's illuminance through the atmosphere at the clouds' height (1.5 km over the camera).
    ill = node(mat, unreal.MaterialExpressionSkyAtmosphereLightIlluminance, -1100, 1700)
    up = node(mat, unreal.MaterialExpressionConstant3Vector, -1600, 1800, constant=unreal.LinearColor(0, 0, 150000, 0))
    at = node(mat, unreal.MaterialExpressionAdd, -1300, 1750)
    connect(campos, "", at, "A")
    connect(up, "", at, "B")
    connect(at, "", ill, "World Position")
    connect(ill, "", c, "SunIll")
    env = node(mat, unreal.MaterialExpressionSkyLightEnvMapSample, -1100, 1900)
    connect(node(mat, unreal.MaterialExpressionConstant3Vector, -1400, 1900, constant=unreal.LinearColor(0, 0, 1, 0)), "", env, "Direction")
    connect(node(mat, unreal.MaterialExpressionConstant, -1400, 2000, r=1.0), "", env, "Roughness")
    connect(env, "", c, "SkyEnv")
    connect(camvec, "", c, "CamVec")
    connect(campos, "", c, "CamPos")
    connect(view_lum, "", c, "ViewLum")
    connect(sun_dir, "", c, "SunDir")
    connect(sun_disk, "", c, "SunDisk")
    connect(wx, "", c, "Wx")
    for n, pin in (("WeatherRect", "WRect"), ("CirrusParams", "Cirrus"), ("NightParams", "Night"), ("StarRot0", "Rot0"), ("StarRot1", "Rot1"),
                   ("StarRot2", "Rot2"), ("MoonDir", "MoonDir"), ("SunTrue", "SunTrue"), ("CacheParams", "CacheP"), ("CacheSun", "CacheSun"),
                   ("GlowDomesA", "GlowA"), ("GlowDomesB", "GlowB"), ("SkylineP", "SkylineP")):
        connect(vecs[n], "RGBA", c, pin)
    MEL.connect_material_property(c, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)


LENS_CODE = """
// Visual V5 (High): water on the lens. Raindrops land on the glass, sit, and dry or run off with the apparent wind
// (WindScreen: xy the screen direction the air pushes them, gravity included; z the air's whole speed over the glass,
// head-on too, m/s; low-passed over 2 s on the CPU, SailingLens::FLensAir); spray after a wave leaves a burst of larger spots.
// Storm look 5 (docs/storm-look/lens-water/; feedback #24: the drops read as grey discs): each drop is a lens, a cap of
// water on the glass with a short focal length, so it shows the scene behind it upside down and wide (the sample point
// mirrored through the drop's centre and spread over LENS_FIELD times its own size: the inverted horizon in every wet
// action-camera frame), its rim dark where the light inside is turned away (total internal reflection at the steep
// edge), with one sharp glint high on it toward the sky, and the edge of a drop on glass is sharp. A slam's spray
// (Spray, from AWaterSurface::LensSpray) throws big splashes and leaves the whole glass filmed and wobbling a moment.
// Feedback #28 (the drops read as a repeating pattern): every drop lives its own life. Each cell's time runs in epochs of
// its own length and phase, and each epoch draws a new drop or none (place, size, shape, glint, whether it runs) from an
// integer hash; the layers' lattices are turned and shifted so their grids never line up; fewer drops; the harder the
// air over the glass (camera speed included) the shorter they last and the more run. SailingLens::DropAt (LensDrops.h)
// is the CPU twin of the placement below and SailingSim.Visual.LensDrops holds it: keep them in step.
// Returns the UV shift (xy), the water's mask (z) and the gain on the refracted light (w: the rim's shade and the glint).
float2 uv = GetViewportUV(Parameters);
float aspect = View.ViewSizeAndInvSize.x * View.ViewSizeAndInvSize.w;
float2 wdir = normalize(Wind.xy + float2(0.0, 1e-3));
float windShare = saturate((Wind.z - 3.0) / 12.0);
float rain = saturate(Rain);
float2 offset = float2(0.0, 0.0);
float mask = 0.0, gain = 1.0;
for (int layer = 0; layer < 4; layer++)
{
    // Three sizes of rain drop, and a fourth of the big splashes a slam throws.
    bool splash = layer == 3;
    float scale = layer == 0 ? 11.0f : (layer == 1 ? 17.0f : (layer == 2 ? 26.0f : 5.0f));
    float chance = splash ? 0.35 * Spray * Spray
        : (layer == 0 ? 0.16 * rain + 0.35 * Spray : (layer == 1 ? 0.13 * rain + 0.12 * Spray : 0.10 * rain + 0.06 * Spray));
    if (chance < 0.002)
        continue;   // (nearly) dry glass: no drop layers
    float visible = splash ? 0.9f : lerp(0.9, 0.4, windShare);
    // The layer's lattice, turned and shifted so no two layers' grids line up.
    float ca = cos(0.7 * layer), sa = sin(0.7 * layer);
    float2 sp = uv * float2(aspect, 1.0) * scale;
    float2 p = float2(ca * sp.x - sa * sp.y, sa * sp.x + ca * sp.y) + float2(0.37, 0.61) * layer;
    float2 wl = float2(ca * wdir.x - sa * wdir.y, sa * wdir.x + ca * wdir.y);
    // A drop's tail runs past its own cell, so look in the four cells nearest this pixel. Every drop is kept within 0.66
    // of a cell of its centre, and centres stay 0.2 to 0.8 into their cell (a running drop too), so those four always hold it.
    float2 base = floor(p - 0.5);
    for (int iy = 0; iy < 2; iy++)
    {
        for (int ix = 0; ix < 2; ix++)
        {
            float2 cell = base + float2(ix, iy);
            int2 ci = int2(cell);
            uint seed = (uint(ci.x) * 0x8da6b343u) ^ (uint(ci.y) * 0xd8163841u) ^ (uint(layer) * 0xcb1ab31fu);
            float r[12];
            for (int k0 = 0; k0 < 12; k0++)
                r[k0] = 0.0;
            uint h = seed;
            for (int k1 = 0; k1 < 2; k1++)
            {
                h ^= h >> 16; h *= 0x7feb352du; h ^= h >> 15; h *= 0x846ca68bu; h ^= h >> 16;   // lowbias32
                r[k1] = float(h >> 8) * (1.0 / 16777216.0);
            }
            // The cell's own clock: epochs of 0.6 to 1.4 times the layer's period, in its own phase; each draws anew.
            float period = (splash ? 6.0f : 4.5f) * (0.6 + 0.8 * r[0]);
            float tt = T / period + r[1];
            float epoch = floor(tt);
            float age = tt - epoch;
            h = seed ^ (uint(epoch + 1.0) * 0x9e3779b9u);
            h ^= h >> 16; h *= 0x7feb352du; h ^= h >> 15; h *= 0x846ca68bu; h ^= h >> 16;
            r[2] = float(h >> 8) * (1.0 / 16777216.0);
            if (r[2] < chance)
            {
                for (int k2 = 3; k2 < 12; k2++)
                {
                    h ^= h >> 16; h *= 0x7feb352du; h ^= h >> 15; h *= 0x846ca68bu; h ^= h >> 16;
                    r[k2] = float(h >> 8) * (1.0 / 16777216.0);
                }
            }
            float present = saturate((chance - r[2]) / 0.05);
            if (present > 0.0)
            {
                float life = saturate(age / 0.03) * (1.0 - smoothstep(0.6 * visible, visible, age)) * (splash ? Spray : 1.0f);
                // Many small drops, a few big ones; they shrink as they dry.
                float rad = (splash ? 0.18 + 0.14 * r[3] : 0.07 + 0.23 * r[3] * r[3]) * (1.0 - 0.35 * smoothstep(0.5 * visible, visible, age));
                float aspectD = 0.8 + 0.25 * r[8];
                float2 c = float2(r[4], r[5]) * 0.6 + 0.2;
                // Runs once the air is strong enough for it, easing in (a drop starting to run mid-life slides, never jumps).
                float runW = splash ? 0.0f : saturate((0.7 * windShare - r[6]) / 0.05);
                if (runW > 0.0)
                {
                    // As far along the push as the centre's box allows.
                    float rx = wl.x > 0.0 ? (0.8 - c.x) / max(wl.x, 1e-4) : (c.x - 0.2) / max(-wl.x, 1e-4);
                    float ry = wl.y > 0.0 ? (0.8 - c.y) / max(wl.y, 1e-4) : (c.y - 0.2) / max(-wl.y, 1e-4);
                    c += wl * (min(rx, ry) * (0.5 + 0.5 * r[7]) * smoothstep(0.15, visible, age) * runW);
                }
                float2 d = p - cell - c;
                // Streaked along the way it runs (a running drop drags a tail; a sitting one only leans), never past 0.66 of a cell.
                float along = dot(d, wl), across = dot(d, float2(-wl.y, wl.x));
                float tail = lerp(0.6 * windShare, 2.0, runW);
                float stretch = min(1.0 + tail * saturate(along * 4.0 + 0.5), 0.66 / (rad * 1.1));
                float2 q = float2(along / stretch, across / aspectD) / rad;   // the drop's own frame, its rim near 1
                // No drop on glass is a perfect circle: a gentle wobble of up to 5% on its outline, two and three lobes (the
                // PC's 4K stills: five-lobe wobble at 10% read as faceted pebbles). Worked out only near the rim: past 1.15
                // the drop is nothing whatever the wobble.
                float rr = length(q);
                if (rr < 1.15)
                {
                    float th = atan2(q.y, q.x + 1e-5);
                    rr /= 1.0 + 0.03 * sin(2.0 * th + 6.2832 * r[7]) + 0.02 * sin(3.0 * th + 6.2832 * r[9]);
                }
                float drop = smoothstep(1.0, 0.9, rr) * life * present;
                // A pixel looks through one drop, the strongest over it (the shifts of overlapping drops used to add up).
                if (drop > mask)
                {
                    // Back to the screen's axes (cells).
                    float2 ds = float2(ca * d.x + sa * d.y, -sa * d.x + ca * d.y);
                    // The lens: the view through it mirrored through its centre and spread (the shift from this pixel to there).
                    float2 dUv = ds / (scale * float2(aspect, 1.0));
                    offset = dUv * (1.0 + LENS_FIELD) * drop;
                    // The rim's dark ring and the glint, high on the drop toward the sky (screen up is -v), a little
                    // different on each.
                    float2 gq = ds / rad - float2(-0.25 + 0.2 * (r[10] - 0.5), -0.45 + 0.15 * (r[11] - 0.5));
                    float g = saturate(1.0 - length(gq) / 0.2);
                    gain = (1.0 - 0.6 * smoothstep(0.55, 0.95, rr)) + (1.2 + 0.6 * r[10]) * g * g;
                    mask = drop;
                }
            }
        }
    }
}
// The film a slam leaves: the glass all wet for a moment, the view through it wobbling.
float film = Spray * Spray;
offset += film * 0.006 * float2(sin(uv.y * 41.0 + T * 3.1) + 0.5 * sin(uv.x * 23.0 - T * 1.7), sin(uv.x * 37.0 - T * 2.6) + 0.5 * sin(uv.y * 19.0 + T * 2.2));
mask = max(mask, 0.55 * film);
// A drop near the frame's edge looks past it: mirror the view back into the frame. Clamped, the edge's last pixels were
// smeared across the drop in streaks.
float2 src = uv - offset;
src = 1.0 - abs(1.0 - abs(src));
offset = uv - src;
return float4(offset, mask, gain);
""".replace("LENS_FIELD", os.environ.get("LENS_FIELD", "4.0"))


def build_lens_water():
    """M_LensWater (Visual V5, High): rain and spray on the camera's glass."""
    mat = new_material("M_LensWater")
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
    mat.set_editor_property("blendable_location", unreal.BlendableLocation.BL_SCENE_COLOR_AFTER_TONEMAPPING)
    rain = scalar(mat, "Rain", 0.0, -1000, 0)
    spray = scalar(mat, "Spray", 0.0, -1000, 100)
    wind = vector(mat, "WindScreen", (0, 1, 0, 0), -1000, 200)
    t = node(mat, unreal.MaterialExpressionTime, -1000, 300)
    c = custom(mat, LENS_CODE, ["Rain", "Spray", "Wind", "T"], unreal.CustomMaterialOutputType.CMOT_FLOAT4, -700, 100)
    connect(rain, "", c, "Rain")
    connect(spray, "", c, "Spray")
    connect(wind, "RGBA", c, "Wind")
    connect(t, "", c, "T")
    vp = custom(mat, "return GetViewportUV(Parameters);", [], unreal.CustomMaterialOutputType.CMOT_FLOAT2, -700, 400)
    off = node(mat, unreal.MaterialExpressionComponentMask, -450, 100, r=True, g=True, b=False, a=False)
    connect(c, "", off, "")
    uv2 = node(mat, unreal.MaterialExpressionSubtract, -300, 200)
    connect(vp, "", uv2, "A")
    connect(off, "", uv2, "B")
    refr = node(mat, unreal.MaterialExpressionSceneTexture, -150, 200)
    refr.set_editor_property("scene_texture_id", unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0)
    # Filtered: the drop shows the scene shifted and magnified, and point sampled its inside was blocky (PC Ultra audit).
    refr.set_editor_property("filtered", True)
    connect(uv2, "", refr, "UVs")
    scene = node(mat, unreal.MaterialExpressionSceneTexture, -150, 0)
    scene.set_editor_property("scene_texture_id", unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0)
    m = node(mat, unreal.MaterialExpressionComponentMask, -450, 300, r=False, g=False, b=True, a=False)
    connect(c, "", m, "")
    # Storm look 5: the drop's gain on the light through it (the rim's shade, the glint; was a constant 1.06).
    dim = node(mat, unreal.MaterialExpressionMultiply, 0, 250)
    k = node(mat, unreal.MaterialExpressionComponentMask, -450, 400, r=False, g=False, b=False, a=True)
    connect(c, "", k, "")
    connect(refr, "Color", dim, "A")
    connect(k, "", dim, "B")
    mix = node(mat, unreal.MaterialExpressionLinearInterpolate, 150, 100)
    connect(scene, "Color", mix, "A")
    connect(dim, "", mix, "B")
    connect(m, "", mix, "Alpha")
    MEL.connect_material_property(mix, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)


# ---------------------------------------------------------------- world, Visual V6
WORLD_FOLDER = "/Game/World"

TREE_WIND_CODE = """
// Visual V6: trees in the wind (MPC_World.Wind: direction xy, speed m/s, gust 0..1). The whole tree leans downwind and
// sways (more toward the crown and the limb tips: vertex colour R), each tree in its own phase (from its position); the
// leaves flutter on top (G: the card's phase). A learner can read the wind's strength and direction off the shore.
float3 inst = ObjPos * 0.01;
float phase = dot(inst.xy, float2(0.0131, 0.0173));
float speed = Wind.z * (1.0 + 0.5 * Wind.w);
float openSpeed = speed;   // wet world: the leaf flip's floor (W.TREE_FLIP)
float2 wdir = Wind.xy;
// W2: each tree reads the wind where it stands, from the water's far wind map (AWaterSurface binds it when the trees are
// in the world: WindFarRect.w = 1): the puffs crossing the shore, the lee, the shifts; the camera's wind beyond the map.
[branch] if (WindFarRect.w > 0.5)
{
    float2 e = abs(inst.xy - WindFarRect.xy) / (0.5 * WindFarRect.z);
    float a = 1.0 - smoothstep(0.75, 0.95, max(e.x, e.y));
    float4 w = WindFar.SampleLevel(WindFarSampler, inst.xy / WindFarRect.z, 0);
    wdir = normalize(lerp(Wind.xy, w.gb * 2.0 - 1.0, a) + float2(1e-4, 0.0));
    speed = lerp(speed, w.r * 20.0, a);
}
// Wet world (docs/wet-world/, Tools/envloop/wet-world/wet_world.py): the gust waves running across the shore rock each tree
// as they pass, and from about 21 kn the crowns thrash. Below a fresh breeze this is V6's sway unchanged.
float s = VC.r;
float VCg = VC.g;
float2 pwXY = inst.xy;
float2 pwDir = wdir;
float pwU = speed;
float pwT = T;
float pwTravel = Travel;
""" + W.GUST + W.TREE_SWAY + W.TREE_FLIP + """
return off * 100.0 * saturate(PlantOn);
"""


_WORLD_MPC = []


def world_collection():
    if _WORLD_MPC:
        return _WORLD_MPC[0]
    path = f"{WORLD_FOLDER}/MPC_World"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        mpc = unreal.load_asset(path)
    else:
        mpc = ASSETS.create_asset("MPC_World", WORLD_FOLDER, unreal.MaterialParameterCollection, unreal.MaterialParameterCollectionFactoryNew())
        p = unreal.CollectionVectorParameter()
        p.set_editor_property("parameter_name", "Wind")
        p.set_editor_property("default_value", unreal.LinearColor(1, 0, 4, 0))
        mpc.set_editor_property("vector_parameters", [p])
    # RenderOrigin (world streaming): the render frame's origin in the map frame, cm (node() adds it to every position).
    vectors = list(mpc.get_editor_property("vector_parameters"))
    if not any(str(x.get_editor_property("parameter_name")) == "RenderOrigin" for x in vectors):
        o = unreal.CollectionVectorParameter()
        o.set_editor_property("parameter_name", "RenderOrigin")
        o.set_editor_property("default_value", unreal.LinearColor(0, 0, 0, 0))
        vectors.append(o)
        mpc.set_editor_property("vector_parameters", vectors)
    # ShoreWash (docs/shore-wash/): the shore's wave clock for the banks' materials (cycles, period s, wave height m, on),
    # set by ASailingEnvironment from AWaterSurface::GetShoreWash. Off by default.
    if not any(str(x.get_editor_property("parameter_name")) == "ShoreWash" for x in vectors):
        o = unreal.CollectionVectorParameter()
        o.set_editor_property("parameter_name", "ShoreWash")
        o.set_editor_property("default_value", unreal.LinearColor(0, 2, 0, 0))
        vectors.append(o)
        mpc.set_editor_property("vector_parameters", vectors)
    # Wetness (docs/wet-world/, Sailing::FGroundWetness): x the film of water while it rains, y the ground soaked dark, z the
    # puddles; set by ASailingEnvironment. Dry by default.
    if not any(str(x.get_editor_property("parameter_name")) == "Wetness" for x in vectors):
        o = unreal.CollectionVectorParameter()
        o.set_editor_property("parameter_name", "Wetness")
        o.set_editor_property("default_value", unreal.LinearColor(0, 0, 0, 0))
        vectors.append(o)
        mpc.set_editor_property("vector_parameters", vectors)
    # Night (0 day .. 1 full night): lamps, lit windows and vehicle lights (Visual V6), set by ASailingEnvironment.
    scalars = list(mpc.get_editor_property("scalar_parameters"))
    # PlantWind (docs/wet-world/): scales the shore plants' and trees' motion; 1 by default, 0 with -SailingStillPlants.
    if not any(str(x.get_editor_property("parameter_name")) == "PlantWind" for x in scalars):
        n = unreal.CollectionScalarParameter()
        n.set_editor_property("parameter_name", "PlantWind")
        n.set_editor_property("default_value", 1.0)
        scalars.append(n)
    # GustTravel (docs/wet-world/): the gust waves' run downwind, m, summed by Sailing::FGustTravel and wrapped at
    # wet_world.GUST_WRAP_M (never speed x time in a shader: a change of wind would jump every plant's phase).
    if not any(str(x.get_editor_property("parameter_name")) == "GustTravel" for x in scalars):
        n = unreal.CollectionScalarParameter()
        n.set_editor_property("parameter_name", "GustTravel")
        n.set_editor_property("default_value", 0.0)
        scalars.append(n)
    # PlantWindRange (docs/wet-world/): how far the shore plants move, m, per tier (SailingPlants::WindRangeM).
    if not any(str(x.get_editor_property("parameter_name")) == "PlantWindRange" for x in scalars):
        n = unreal.CollectionScalarParameter()
        n.set_editor_property("parameter_name", "PlantWindRange")
        n.set_editor_property("default_value", W.PLANT_RANGE_M["High"])
        scalars.append(n)
    # WaterZ (Graphics G2): the water surface's world height (cm), for the wet band along every shore.
    # Site (E1): the world's wear site, 0 lake / 1 bay / 2 Gulf (WearSiteFor), for the baked tiles that carry no seed.
    # Autumn, Spring (T1): the season on the trees, from the session's date (ASailingEnvironment).
    # Land (marseille-look): the world's dress, 0 prairie / 1 garrigue (FLakeData::Land), for M_Terrain and M_FarLand.
    for name in ("Night", "WaterZ", "Site", "Autumn", "Spring", "Land"):
        if not any(str(x.get_editor_property("parameter_name")) == name for x in scalars):
            n = unreal.CollectionScalarParameter()
            n.set_editor_property("parameter_name", name)
            n.set_editor_property("default_value", 0.0)
            scalars.append(n)
    mpc.set_editor_property("scalar_parameters", scalars)
    unreal.EditorAssetLibrary.save_loaded_asset(mpc)
    _WORLD_MPC.append(mpc)
    return mpc


def import_texture(src, folder, srgb=True):
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", src)
    task.set_editor_property("destination_path", folder)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", True)
    ASSETS.import_asset_tasks([task])
    tex = unreal.load_asset(f"{folder}/{os.path.splitext(os.path.basename(src))[0]}")
    tex.set_editor_property("srgb", srgb)
    unreal.EditorAssetLibrary.save_loaded_asset(tex)
    return tex


TREE_SCANS = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "Inputs", "trees", "ambientcg")
TREE_SCAN_FOLDER = "/Game/World/Trees/Scanned"


def scan_texture(name, src, folder, kind, flip_green=False):
    """T2: a scanned map imported as `name`: colour (sRGB), normal (flip_green for GL normals) or roughness."""
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", src)
    task.set_editor_property("destination_path", folder)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", False)
    ASSETS.import_asset_tasks([task])
    tex = unreal.load_asset(f"{folder}/{name}")
    if kind == "normal":
        tex.set_editor_property("srgb", False)
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        tex.set_editor_property("flip_green_channel", flip_green)
    elif kind in ("rough", "mask"):
        tex.set_editor_property("srgb", False)
        compression = unreal.TextureCompressionSettings
        tex.set_editor_property("compression_settings", compression.TC_MASKS if kind == "mask" else compression.TC_GRAYSCALE)
    unreal.EditorAssetLibrary.save_loaded_asset(tex)
    return tex


def wetness_param(mat, x, y):
    """MPC_World.Wetness (docs/wet-world/): x film, y soaked, z puddles (a collection vector: float4 into a Custom node)."""
    return node(mat, unreal.MaterialExpressionCollectionParameter, x, y, collection=world_collection(), parameter_name="Wetness")


def tree_wind(mat, leaf, x=-1200, y=600):
    mpc = world_collection()
    wind = node(mat, unreal.MaterialExpressionCollectionParameter, x, y, collection=mpc, parameter_name="Wind")
    vc = node(mat, unreal.MaterialExpressionVertexColor, x, y + 100)
    obj = node(mat, unreal.MaterialExpressionObjectPositionWS, x, y + 200)
    t = node(mat, unreal.MaterialExpressionTime, x, y + 300)
    lf = node(mat, unreal.MaterialExpressionConstant, x, y + 400, r=1.0 if leaf else 0.0)
    white = unreal.load_asset("/Engine/EngineResources/WhiteSquareTexture")
    far_tex = node(mat, unreal.MaterialExpressionTextureObjectParameter, x, y + 500, parameter_name="WindFar", texture=white)
    far_rect = vector(mat, "WindFarRect", (0, 0, 16000, 0), x, y + 600)
    on = node(mat, unreal.MaterialExpressionCollectionParameter, x, y + 700, collection=mpc, parameter_name="PlantWind")
    c = custom(mat, TREE_WIND_CODE, ["VC", "ObjPos", "Wind", "T", "Leaf", "WindFar", "WindFarRect", "PlantOn", "Travel"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, x + 400, y,
               extra_outputs=[("Flip", unreal.CustomMaterialOutputType.CMOT_FLOAT1)])
    connect(on, "", c, "PlantOn")
    connect(node(mat, unreal.MaterialExpressionCollectionParameter, x, y + 800, collection=mpc, parameter_name="GustTravel"), "", c, "Travel")
    connect(far_tex, "", c, "WindFar")
    connect(far_rect, "RGBA", c, "WindFarRect")
    connect(vc, "", c, "VC")
    connect(obj, "", c, "ObjPos")
    connect(wind, "", c, "Wind")
    connect(t, "", c, "T")
    connect(lf, "", c, "Leaf")
    MEL.connect_material_property(c, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    mat.set_editor_property("max_world_position_offset_displacement", W.TREE_MAX_WPO_CM)
    # Wet world: the gust's leaf flip (W.TREE_FLIP), worked out per vertex and carried to the pixels for W.FLIP_TONE.
    vi = node(mat, unreal.MaterialExpressionVertexInterpolator, x + 700, y + 300)
    connect(c, "Flip", vi, "")
    return vi


def world_material(name):
    path = f"{WORLD_FOLDER}/{name}"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    mat = ASSETS.create_asset(name, WORLD_FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    mat.set_editor_property("used_with_nanite", True)
    return mat


# T1 (round 12, Inputs/clouds-trees/plan.md): each tree's own green and the season, shared by the leaf cards and the opaque
# crowns. Per instance (LakeTerrainActor, FTreeLook): CD0 its green (0 yellow-green .. 1 blue-green), CD1 how much it
# turns (0 the evergreens), CD2 its autumn colour (0 russet-brown, the post oaks; 1 yellow, the cedar elms). MPC_World's
# Autumn and Spring follow the session's date.
TREE_LOOK = """
float lumT = dot(c, float3(0.3, 0.59, 0.11));
// One hue per tree in both LODs. Cooler inner leaf clumps, brighter
// yellow-green outer growth. The existing seasonal controls take over in fall.
float flush = smoothstep(0.12,0.88,VC.r) * Dec;
c *= lerp(float3(0.78,1.04,1.12),float3(1.16,1.29,0.84),flush);
c = lerp(c * float3(1.45, 1.35, 0.6), c * float3(0.72, 0.9, 1.15), Tint) * (0.75 + 0.55 * frac(Tint * 7.13));   // dark crowns need the range to read
c = lerp(c, lumT * float3(1.05, 1.25, 0.45) * 1.4, Spring * Dec * 0.6);
float3 au = lerp(float3(0.30, 0.15, 0.05), float3(0.55, 0.42, 0.06), Hue) * (lumT * 2.2 + 0.02);
c = lerp(c, au, saturate(Autumn * Dec * 2.0 - 0.1));   // the early turners show colour by mid-October
"""


def tree_look_inputs(mat, cnode, x, y):
    """Wires TREE_LOOK's inputs: the instance's three custom floats and MPC_World's season."""
    for i, (pin, dflt) in enumerate((("Tint", 0.5), ("Dec", 0.0), ("Hue", 0.0))):
        connect(node(mat, unreal.MaterialExpressionPerInstanceCustomData, x, y + 80 * i, data_index=i, const_default_value=dflt), "", cnode, pin)
    for i, name in enumerate(("Autumn", "Spring")):
        cp = node(mat, unreal.MaterialExpressionCollectionParameter, x, y + 240 + 80 * i)
        cp.set_editor_property("collection", world_collection())
        cp.set_editor_property("parameter_name", name)
        connect(cp, "", cnode, name)


def build_grove_crown():
    """Use leaf sprays inside near crowns. Keep the opaque lighting and distance meshes."""
    atlas = unreal.load_asset(f"{WORLD_FOLDER}/T_LeafAtlas")
    if not atlas:
        raise RuntimeError("Build the tree materials before the grove crown")
    mat = world_material("M_GroveCrown")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
    mat.set_editor_property("opacity_mask_clip_value", 0.41)
    # Two oblique projections avoid pole stretching. Coordinates exclude wind
    # displacement so each leaf travels with the same part of the tree.
    code = """
float3 p = WP * 0.01;
float2 a = float2(dot(p.xy,float2(0.76,0.65)), p.z+0.34*p.y);
float2 b = float2(dot(p.xy,float2(-0.65,0.76)), p.z-0.41*p.x);
float4 front = Texture2DSample(Spray,SpraySampler,a*float2(0.39,0.78)+Tint);
float4 rear = Texture2DSample(Spray,SpraySampler,b*float2(0.27,0.54)-Hue);
float coverage = max(front.a,0.87*rear.a);
// Retain filled centres as individual sprays shrink below pixel size.
Mask = lerp(coverage,1.0,smoothstep(35.,105.,length(WP-Cam)*0.01));
float3 col = lerp(rear.rgb*0.68,front.rgb,front.a);
float3 c = lerp(float3(0.036,0.073,0.021),col*0.84,saturate(coverage));
""" + TREE_LOOK + W.FLIP_TONE + "return c;\n"
    c = custom(mat, code, ["WP","Cam","Spray","VC","Tint","Dec","Hue","Autumn","Spring","Flip","PlantPx"],
               unreal.CustomMaterialOutputType.CMOT_FLOAT3, -280, 0,
               extra_outputs=[("Mask", unreal.CustomMaterialOutputType.CMOT_FLOAT1)])
    wp = node(mat, unreal.MaterialExpressionWorldPosition, -1000, -420,
              world_position_shader_offset=unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
    connect(wp, "", c, "WP")
    connect(node(mat, unreal.MaterialExpressionCameraPositionWS, -900, -280), "", c, "Cam")
    connect(node(mat, unreal.MaterialExpressionTextureObject, -820, -100, texture=atlas), "", c, "Spray")
    connect(node(mat, unreal.MaterialExpressionVertexColor, -820, 50), "", c, "VC")
    tree_look_inputs(mat, c, -820, 200)
    connect(tree_wind(mat, False), "", c, "Flip")
    connect(node(mat, unreal.MaterialExpressionCollectionParameter, -900, 700, collection=world_collection(), parameter_name="PlantWind"), "", c, "PlantPx")
    MEL.connect_material_property(c, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(c, "", unreal.MaterialProperty.MP_SUBSURFACE_COLOR)
    MEL.connect_material_property(c, "Mask", unreal.MaterialProperty.MP_OPACITY_MASK)
    MEL.connect_material_property(node(mat, unreal.MaterialExpressionConstant, -240, 350, r=0.78), "", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)


def build_trees_materials():
    """M_TreeLeaves / M_TreeBark (Visual V6): leaf cards cut from the atlas (two-sided foliage, lit through), bark, wind."""
    import os as _os
    atlas_src = _os.path.join(_os.path.dirname(_os.path.dirname(_os.path.abspath(__file__))), "Artifacts", "models", "world", "T_LeafAtlas.png")
    # The PC has no venv to draw the atlas (make-content.sh does): keep the imported one when there is no fresh PNG.
    atlas = import_texture(atlas_src, WORLD_FOLDER) if _os.path.exists(atlas_src) else unreal.load_asset(f"{WORLD_FOLDER}/T_LeafAtlas")
    # T2: the photographed leaves' normals, composed with the atlas (make_leaf_atlas.py, GL normals: green flipped here).
    normal_src = atlas_src.replace("T_LeafAtlas.png", "T_LeafAtlasN.png")
    leaf_normals = scan_texture("T_LeafAtlasN", normal_src, WORLD_FOLDER, "normal", flip_green=True) if _os.path.exists(normal_src) \
        else unreal.load_asset(f"{WORLD_FOLDER}/T_LeafAtlasN")
    leaves = world_material("M_TreeLeaves")
    leaves.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    leaves.set_editor_property("two_sided", True)
    leaves.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
    tex = node(leaves, unreal.MaterialExpressionTextureSample, -800, 0, texture=atlas)
    vc = node(leaves, unreal.MaterialExpressionVertexColor, -800, 250)
    code = """
// Each card a little different: yellower, darker, bluer (B: the card's tint); the crown's sunny outside paler.
float3 c = Tex.rgb;
float t = VC.b;
c *= lerp(float3(0.82, 0.86, 0.78), float3(1.15, 1.1, 0.9), t);
c = lerp(c, c * float3(1.15, 1.08, 0.85), VC.r * 0.35);
""" + TREE_LOOK + W.FLIP_TONE + "return c;\n"
    tint = custom(leaves, code, ["Tex", "VC", "Tint", "Dec", "Hue", "Autumn", "Spring", "Flip", "PlantPx"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -500, 0)
    connect(tex, "RGB", tint, "Tex")
    connect(vc, "", tint, "VC")
    tree_look_inputs(leaves, tint, -800, 400)
    sss = node(leaves, unreal.MaterialExpressionMultiply, -300, 150)
    k = node(leaves, unreal.MaterialExpressionConstant3Vector, -500, 200, constant=unreal.LinearColor(0.71, 0.86, 0.38, 1))
    connect(tint, "", sss, "A")
    connect(k, "", sss, "B")
    # Wet world: leaves take a sheen in the rain (MPC_World.Wetness.x).
    rough = custom(leaves, "return lerp(0.62, %.2f, saturate(Wetness.x));" % W.LEAF_WET_ROUGH, ["Wetness"], unreal.CustomMaterialOutputType.CMOT_FLOAT1, -300, 300)
    connect(wetness_param(leaves, -500, 300), "", rough, "Wetness")
    # T1: a crown's inside is in its own shade. The cards' vertex red is how far out they sit (the sunny outside 1); the
    # sky and Lumen's indirect light reach the inside a third as much (direct sun is the shadow maps').
    ao = custom(leaves, "return lerp(0.3, 1.0, saturate(VC.r * 1.4));", ["VC"], unreal.CustomMaterialOutputType.CMOT_FLOAT1, -300, 400)
    connect(vc, "", ao, "VC")
    MEL.connect_material_property(ao, "", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    MEL.connect_material_property(tint, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(sss, "", unreal.MaterialProperty.MP_SUBSURFACE_COLOR)
    MEL.connect_material_property(tex, "A", unreal.MaterialProperty.MP_OPACITY_MASK)
    MEL.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    if leaf_normals:
        tn = node(leaves, unreal.MaterialExpressionTextureSample, -800, -300, texture=leaf_normals)
        tn.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
        MEL.connect_material_property(tn, "RGB", unreal.MaterialProperty.MP_NORMAL)
    connect(tree_wind(leaves, True), "", tint, "Flip")
    # -SailingDebugFlip read in the pixel shader too (W.FLIP_TONE: cyan = the flag arrives, the interpolated value doesn't).
    connect(node(leaves, unreal.MaterialExpressionCollectionParameter, -800, 700, collection=world_collection(), parameter_name="PlantWind"), "", tint, "PlantPx")
    MEL.recompile_material(leaves)
    unreal.EditorAssetLibrary.save_loaded_asset(leaves)

    # The distant crowns: opaque, leafy in colour and shading (dappled by world-space noise), swaying with the rest.
    crown = world_material("M_TreeCrown")
    wp = node(crown, unreal.MaterialExpressionWorldPosition, -900, 0)
    vc2 = node(crown, unreal.MaterialExpressionVertexColor, -900, 150)
    code = """
float3 p = WP * 0.01;
float n = frac(sin(dot(floor(p * 1.7), float3(12.9898, 78.233, 37.719))) * 43758.5453);
float m = 0.5 + 0.5 * sin(p.x * 2.1 + sin(p.y * 1.7) * 2.0) * sin(p.y * 2.3 + p.z * 1.9);
float3 c = lerp(float3(0.045, 0.085, 0.03), float3(0.10, 0.16, 0.06), m * 0.6 + n * 0.4);
// Graphics G8 (round 8: "trees are too round"): the blobs were lit as the smooth spheres they are, a bright top shading
// round to a dark underside. A crown is leaf clumps facing every way: the normal is the facet's (position derivatives:
// VertexNormalWS isn't world space on Nanite instances here) bent hard toward a clump field of two scales, and the
// clumps' hollows darker. A near tree's core (vertex alpha 0) is its deep inside, darker still and lit mostly by the
// clump field, so it reads as shade between the cards rather than a ball behind them.
float3 gn = normalize(cross(ddy(p), ddx(p)));
gn = dot(gn, V) < 0.0 ? -gn : gn;
float3 j = sin(p * float3(5.3, 4.7, 6.1) + sin(p.yzx * 3.1) * 1.7) + 0.6 * sin(p.zxy * float3(13.1, 11.7, 12.3) + sin(p * 7.3) * 1.3);
float hollow = saturate(0.5 + 0.35 * (j.x + j.y + j.z) / 2.4);
Nrm = normalize(lerp(gn, normalize(j + float3(0.0, 0.0, 0.9)), lerp(0.85, 0.6, VA)));
c = c * lerp(0.85, 1.15, VC.b) * lerp(0.32, 1.0, VA) * lerp(0.6, 1.1, hollow);
""" + TREE_LOOK + W.FLIP_TONE + "return c;\n"
    cc = custom(crown, code, ["WP", "VC", "VA", "V", "Tint", "Dec", "Hue", "Autumn", "Spring", "Flip", "PlantPx"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -600, 0,
                extra_outputs=[("Nrm", unreal.CustomMaterialOutputType.CMOT_FLOAT3)])
    tree_look_inputs(crown, cc, -900, 500)
    connect(wp, "", cc, "WP")
    connect(vc2, "", cc, "VC")
    connect(vc2, "A", cc, "VA")
    connect(node(crown, unreal.MaterialExpressionCameraVectorWS, -900, 300), "", cc, "V")
    crown.set_editor_property("tangent_space_normal", False)
    MEL.connect_material_property(cc, "Nrm", unreal.MaterialProperty.MP_NORMAL)
    rr = node(crown, unreal.MaterialExpressionConstant, -300, 200, r=0.75)
    MEL.connect_material_property(cc, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(rr, "", unreal.MaterialProperty.MP_ROUGHNESS)
    connect(tree_wind(crown, False), "", cc, "Flip")
    connect(node(crown, unreal.MaterialExpressionCollectionParameter, -900, 700, collection=world_collection(), parameter_name="PlantWind"), "", cc, "PlantPx")
    MEL.recompile_material(crown)
    unreal.EditorAssetLibrary.save_loaded_asset(crown)

    bark = world_material("M_TreeBark")
    uv = node(bark, unreal.MaterialExpressionTextureCoordinate, -800, 0)
    # T2: scanned bark (ambientCG Bark001, CC0, Inputs/trees/ambientcg): the trunks' UVs wrap once round (U) and run at
    # two per metre (V), so the scan is laid twice round and once a metre, the ridges vertical.
    bark_src = _os.path.join(TREE_SCANS, "Bark001", "Bark001_1K-JPG_")
    if _os.path.exists(bark_src + "Color.jpg"):
        bark_c = scan_texture("T_Bark001_C", bark_src + "Color.jpg", TREE_SCAN_FOLDER, "color")
        bark_n = scan_texture("T_Bark001_N", bark_src + "NormalDX.jpg", TREE_SCAN_FOLDER, "normal")
        bark_r = scan_texture("T_Bark001_R", bark_src + "Roughness.jpg", TREE_SCAN_FOLDER, "rough")
    else:
        bark_c, bark_n, bark_r = (unreal.load_asset(f"{TREE_SCAN_FOLDER}/{n}") for n in ("T_Bark001_C", "T_Bark001_N", "T_Bark001_R"))
    if bark_c:
        tiled = node(bark, unreal.MaterialExpressionMultiply, -600, 0)
        connect(uv, "", tiled, "A")
        connect(node(bark, unreal.MaterialExpressionConstant2Vector, -800, 100, r=2.0, g=0.5), "", tiled, "B")
        tc = node(bark, unreal.MaterialExpressionTextureSample, -400, -100, texture=bark_c)
        tn = node(bark, unreal.MaterialExpressionTextureSample, -400, 150, texture=bark_n)
        tn.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
        tr = node(bark, unreal.MaterialExpressionTextureSample, -400, 400, texture=bark_r)
        tr.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE)
        for t in (tc, tn, tr):
            connect(tiled, "", t, "UVs")
        # A shade darker and greyer than the scan's daylight photo (the old bark's range: 0.16 to 0.30).
        # Wet world: bark goes nearly black and a little glossy in the rain (W.BARK).
        dim = custom(bark, "float3 col = C * float3(0.69, 0.65, 0.59) * (0.81 + 0.34*smoothstep(0.06,0.29,C.g));\nfloat rough = R;\n" + W.BARK + "Rough = rough;\nreturn col;\n",
                     ["C", "R", "Wetness"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -200, -100,
                     extra_outputs=[("Rough", unreal.CustomMaterialOutputType.CMOT_FLOAT1)])
        connect(tc, "RGB", dim, "C")
        connect(tr, "R", dim, "R")
        connect(wetness_param(bark, -400, 600), "", dim, "Wetness")
        MEL.connect_material_property(dim, "", unreal.MaterialProperty.MP_BASE_COLOR)
        MEL.connect_material_property(tn, "RGB", unreal.MaterialProperty.MP_NORMAL)
        MEL.connect_material_property(dim, "Rough", unreal.MaterialProperty.MP_ROUGHNESS)
    else:
        code = """
// Grey-brown bark with vertical furrows and lichen.
float f = 0.5 + 0.5 * sin(UV.x * 6.2832 * 7.0 + sin(UV.y * 9.0) * 1.5);
float n = frac(sin(dot(floor(UV * float2(24.0, 6.0)), float2(12.9898, 78.233))) * 43758.5453);
float3 c = lerp(float3(0.16, 0.13, 0.11), float3(0.30, 0.27, 0.23), f * 0.7 + n * 0.3);
c = lerp(c, float3(0.35, 0.38, 0.30), step(0.92, n) * 0.6);
float3 col = c;
float rough = 0.85;
""" + W.BARK + """
Rough = rough;
return col;
"""
        bc = custom(bark, code, ["UV", "Wetness"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -500, 0,
                    extra_outputs=[("Rough", unreal.CustomMaterialOutputType.CMOT_FLOAT1)])
        connect(uv, "", bc, "UV")
        connect(wetness_param(bark, -800, 200), "", bc, "Wetness")
        MEL.connect_material_property(bc, "", unreal.MaterialProperty.MP_BASE_COLOR)
        MEL.connect_material_property(bc, "Rough", unreal.MaterialProperty.MP_ROUGHNESS)
    tree_wind(bark, False)
    MEL.recompile_material(bark)
    unreal.EditorAssetLibrary.save_loaded_asset(bark)


WORLD_SURFACE_CODE = """
// Visual V6: one surface for the generated world (docks, buildings, bridges), set by instance parameters. UV is in
// metres along the part. Pattern: 0 plain, 1 deck planks, 2 shingles, 3 lap siding, 4 concrete, 5 weathered metal,
// 6 asphalt with lane markings (U across from the left edge, V along), 7 riprap, 8 ship topsides, 9 wooden pilings,
// 10 moulded white plastic, 11 black polyethylene (floats, rub strips). Night lights the windows and anything with Glow.
float2 uv = UV;
float3 c = Color.rgb;
float r = Rough;
float n = WHASH((floor(uv * float2(7.0, 7.0))) + float2(12.9898, 78.233));
// Smooth value noise (blotches about 1.4 m across), for concrete and weathered steel.
float2 p = uv * 0.7;
float2 i0 = floor(p), f0 = smoothstep(0.0, 1.0, frac(p));
float h00 = WHASH((i0) + float2(12.99, 78.23)), h10 = WHASH((i0 + float2(1, 0)) + float2(12.99, 78.23));
float h01 = WHASH((i0 + float2(0, 1)) + float2(12.99, 78.23)), h11 = WHASH((i0 + float2(1, 1)) + float2(12.99, 78.23));
float blot = lerp(lerp(h00, h10, f0.x), lerp(h01, h11, f0.x), f0.y);
Met = Metal;     // the slot's metallic; rust takes it away (pattern 5)
float3 bump = float3(0, 0, 0);  // tangent-space slope (x along U, y along V) from the patterns that have relief
// Environment E1 (docs/environment-1): the structure's seeded wear (FWearSeed), per instance on the private docks and
// boathouses (custom data 10-15). The baked kit tiles are one mesh per tile with no instance data, so they hash it per
// 4 m of world plan, with the README's ranges (Fixed water contact) and the world's site from MPC_World.
float2 wcell = floor(WP.xy / 400.0);
//@TIMBER_ID
float wh1 = WHASH((wcell) + float2(12.9898, 78.233));
float wh2 = WHASH((wcell) + float2(39.346, 11.135));
float wh3 = WHASH((wcell) + float2(73.156, 52.235));
bool seeded = CD10 >= 0.0;
float site = seeded ? CD14 : Site;
float age = seeded ? CD10 : 25.0 * wh1;
float care = seeded ? saturate(CD11) : saturate(0.25 + 0.75 * wh2 - 0.3 * age / 25.0);
float sun = seeded ? saturate(CD12) : 0.5 + 0.3 * (wh3 - 0.5);
float2 wetRange = site < 0.5 ? float2(0.3, 0.9) : (site < 1.5 ? float2(0.5, 1.0) : float2(0.9, 1.6));
float wetM = seeded ? max(CD13, 0.0) : lerp(wetRange.x, wetRange.y, frac(wh1 * 7.31));
float variant = seeded ? CD15 : floor(frac(wh2 * 13.7) * 8.0);
float salt = step(0.5, site);
float aged = saturate(age / 25.0);
float zw = WP.z * 0.01;  // metres above the datum (the pool, or MLLW): fixed structures' bands span the level's range
// Texture loop, club docks (docs/texloop-dock): the boats' time/dirt split (docs/texture-loop) on the same Age and Care.
// dkT: what the years do whatever the care (silvering, checks, chalk, scuffs); dkD: what care removes (grime, mildew,
// slime, silt, droppings). Patterns 1, 9, 11 and the ramp read them; the rest keep aged.
float dkT = saturate(0.25 * (1.0 - exp(-age / 0.75)) + 0.75 * (1.0 - exp(-age / 18.0)));
float dkD = saturate((1.0 - exp(-age)) * (0.15 + 0.85 * (1.0 - care)));
// Variant: each structure's own batch of timber or paint, plus or minus 4%.
c *= 1.0 + 0.04 * (frac(variant * 0.618 + 0.31) * 2.0 - 1.0);
if (Pattern > 0.5 && Pattern < 1.5)
{
    // Graphics G8 (round 8: "the pier elements lack textures and details"): wooden decking. 14 cm boards with 1 cm gaps,
    // cut to lengths with staggered butt joints; grain lines that wander, checks (drying splits) along it, knots, rows of
    // screws over the joists every 40 cm, dirt in the gaps and at the ends, and relief at the gaps.
    // Texture loop, club docks (Tools/texloop/cards/dock.json, docs/texloop-dock): it wears on the time/dirt split. The
    // years (dkT) turn fresh honey-tan pine silver within two or three, open more and wider checks, raise the grain, dull
    // the screws and bleed black iron stains along the grain from them; a kept old dock has had boards replaced. Dirt
    // (dkD, what a scrub and a pressure wash take off) is the lake's grime, black mildew in blotches and specks where the
    // sun doesn't reach, green at the board edges, and gull droppings.
    float vb = uv.y / 0.15;
    float board = floor(vb), fv = frac(vb);
    float b = WHASH(float2(board * 91.7, 7.0));
    float len = 2.4 + 1.2 * frac(b * 7.1);
    float ux = uv.x / len + b * 3.7;
    float piece = floor(ux), fu = frac(ux);
//@BOARD_CUT
    float pb = WHASH(float2(board * 91.7 + piece * 37.3, 7.0));
    float gap = smoothstep(0.915, 0.935, fv);
    float buttMask = 1.0 - smoothstep(0.0, 0.004 / len, min(fu, 1.0 - fu));
    // Grain: fine lines along the board, bent by a slow wobble, and a few darker late-wood lines.
    float wob = sin(uv.x * 1.3 + pb * 20.0) * 0.35 + sin(uv.x * 4.1 + pb * 7.0) * 0.08;
    float g1 = sin((fv + wob) * 62.8 + pb * 11.0);
    float g2 = sin((fv + wob * 1.7) * 151.0 + pb * 5.0);
    float grain = 0.5 + 0.3 * g1 + 0.2 * g2;
    float late = smoothstep(0.82, 0.98, abs(sin((fv + wob) * 25.1 + pb * 3.0)));
    // Checks: thin dark splits along the grain, a few per board, of their own length; more and wider with the years.
    float ck = WHASH(float2(floor(uv.x / 0.7 + pb * 5.0) * 17.1 + board * 3.3, 7.0));
    float ckU = frac(uv.x / 0.7 + pb * 5.0);
    float ckLine = exp(-pow((fv - (0.2 + 0.6 * frac(ck * 13.0))) * (170.0 - 95.0 * dkT), 2.0)) * step(0.8 - 0.45 * dkT, ck) * smoothstep(0.0, 0.3, ckU) * (1.0 - smoothstep(0.6, 0.9, ckU));
    // Knots: dark ovals stretched along the grain.
    float2 kq = float2(uv.x / 0.55, fv);
    float kh = WHASH(float2(floor(kq.x) * 61.7 + board * 12.9, 7.0));
    float knot = step(0.8, kh) * (1.0 - smoothstep(0.03, 0.09, length((float2(frac(kq.x) - 0.5, (fv - 0.25 - 0.5 * frac(kh * 9.0)) * 3.0)) * float2(0.55, 0.25))));
    // Screws over the joists: pairs across each board, 40 cm apart along it (metres from the screw: sx along, sy across).
    float jx = frac(uv.x / 0.4);
//@DOCK_JOISTS
    float sx = (jx - 0.5) * 0.4, sy = (abs(fv - 0.45) - 0.27) * 0.15;
    float scr = 1.0 - smoothstep(0.004, 0.009, length(float2(sx, sy)));
    // Iron stain: tannin and the screw's iron go blue-black in the wet, a streak along the grain each side of the head.
    float jIdx = floor(uv.x / 0.4) + board * 7.0 + step(fv, 0.45) * 3.0;
    float sh = WHASH(float2(jIdx * 27.7, 7.0));
    float stain = exp(-pow(sx / (0.012 + 0.05 * sh * dkT), 2.0) - pow(sy / 0.011, 2.0)) * saturate(dkT * 1.6 - 0.15) * (0.35 + 0.65 * sh);
    // The colour: fresh pressure-treated pine is a honey tan; the sun silvers it (faster facing the sun), a replaced board
    // is browner, and dirt and mildew darken it.
    float3 fresh = float3(0.37, 0.25, 0.125), silver = float3(0.30, 0.28, 0.24), dark = float3(0.115, 0.105, 0.085);
    float silvering = saturate(dkT * 1.8) * (0.6 + 0.4 * sun);
    float replaced = step(1.0 - (0.04 + 0.35 * dkT * care), frac(pb * 5.3 + 0.17));
    float3 wood = lerp(fresh * (0.92 + 0.16 * pb), silver * (0.9 + 0.2 * pb), silvering * (1.0 - 0.6 * replaced));
    // Mildew grows in clusters (a 25 cm noise) where a dirty dock stays damp.
    float2 cq = uv / 0.25;
    float2 cqi = floor(cq), cqf = smoothstep(0.0, 1.0, frac(cq));
    float cl = lerp(lerp(WHASH((cqi) + float2(41.3, 17.7)), WHASH((cqi + float2(1, 0)) + float2(41.3, 17.7)), cqf.x),
                    lerp(WHASH((cqi + float2(0, 1)) + float2(41.3, 17.7)), WHASH((cqi + float2(1, 1)) + float2(41.3, 17.7)), cqf.x), cqf.y);
    float mild = saturate(saturate(blot - 0.45) * 1.6 + 0.3 * step(0.85, pb) + 0.6 * (1.0 - sun)) * dkD;
    wood = lerp(wood, dark, saturate(0.9 * mild + 0.12 * dkD + 0.35 * dkD * saturate(cl * 2.0 - 0.8)));
    wood *= 0.88 + (0.16 + 0.06 * dkT) * grain - 0.14 * late;
    wood *= (c / max(dot(Color.rgb, float3(0.3, 0.59, 0.11)), 0.05)) * 0.45 + 0.55;
    wood = lerp(wood, wood * 0.35, saturate(ckLine * (0.75 + 0.2 * dkT) + knot * 0.7));
    wood = lerp(wood, wood * float3(0.32, 0.31, 0.33), saturate(stain));
    // Mildew specks: black dots up to a centimetre across, in the same clusters.
    float2 mq = uv / 0.009;
    float mh = WHASH((floor(mq)) + float2(12.99, 78.23));
    float speck = step(1.0 - 0.12 * dkD * dkD * saturate(cl * 3.0 - 1.6), mh) * (1.0 - smoothstep(0.15 + 0.2 * frac(mh * 7.0), 0.3 + 0.2 * frac(mh * 7.0), length(frac(mq) - 0.5)));
    wood = lerp(wood, wood * 0.3, speck * 0.7);
    // Green algae creeping in from the gaps and board ends where it stays damp, on a left dock.
    float edgeK = saturate(1.0 - min(fv, 0.915 - fv) / 0.06) + buttMask;
    wood = lerp(wood, wood * float3(0.62, 0.78, 0.45), saturate(edgeK) * saturate(dkD * 1.4 - 0.5) * (0.5 + 0.5 * blot));
    // Gull droppings: a few chalky splats per square metre on a dock nobody hoses down.
    float2 dq = uv / 0.3;
    float dh = WHASH((floor(dq)) + float2(39.3, 11.1));
    float2 dp = frac(dq) - 0.5 - 0.3 * (float2(frac(dh * 13.1), frac(dh * 7.7)) - 0.5);
    float dr = length(dp * float2(1.0, 1.0 + 0.6 * sin(atan2(dp.y, dp.x) * 3.0 + dh * 20.0)));
    float drop = step(1.0 - 0.18 * saturate(dkD * 1.6 - 0.3), dh) * (1.0 - smoothstep(0.035 + 0.04 * frac(dh * 3.3), 0.05 + 0.05 * frac(dh * 3.3), dr));
    wood = lerp(wood, float3(0.62, 0.62, 0.58) * (0.8 + 0.2 * blot), drop * 0.85);
    wood = lerp(wood, float3(0.24, 0.24, 0.24) * (1.0 - 0.7 * dkT), scr * 0.85);
    // Dirt and wet rot creep in from the gaps and the board ends.
    float edgeDirt = (saturate(1.0 - min(fv, 1.0 - fv) / 0.12) * 0.25 + buttMask * 0.5) * (0.3 + 0.7 * saturate(dkT * 2.0 + dkD));
    c = lerp(wood * (1.0 - 0.3 * edgeDirt), float3(0.04, 0.035, 0.03), max(gap, buttMask));
    r = saturate(r - 0.1 + 0.12 * silvering + (0.08 + 0.04 * dkT) * (1.0 - grain) + 0.1 * gap - 0.35 * scr * (1.0 - dkT));
    // Relief: boards cupped a little (more with the years), eased edges, the grain raised by the weather.
    float cup = (fv - 0.45) * (0.15 + 0.2 * dkT);
    float ease = smoothstep(0.78, 0.86, fv) - (1.0 - smoothstep(0.0, 0.05, fv));
    bump = float3(0.02 * g2 * 0.3, -cup - 0.6 * ease + (0.02 + 0.08 * dkT) * g1 + 0.3 * ckLine, 0);
//@DOCK_DECK
}
else if (Pattern > 8.5 && Pattern < 9.5)
{
    // Graphics G8: treated pine and creosoted pilings (U around in metres, V up from the base): long vertical grain and
    // drying cracks, the wood going grey above, dark and stained in the tide/wave band, green-black algae and mud below.
    // Texture loop, club docks (docs/texloop-dock): a new piling is the treated pine's green-tan with tight cracks and
    // hardly a band; the years (dkT) silver it and open the cracks; dirt (dkD) darkens the band, greens it with slime
    // just above the water, and thickens the growth below.
    float a = uv.x, z = WP.z * 0.01;
    float colH = WHASH(float2(floor(a / 0.9 + 0.5) * 7.3 + floor(WP.x * 0.005) * 1.7 + floor(WP.y * 0.005) * 3.1, 7.0));
//@PILE_ID
    float wob = sin(z * 0.9 + colH * 20.0) * 0.04;
    float grain = 0.5 + 0.18 * sin((a + wob) * 140.0 + colH * 9.0 + 2.0 * sin(z * 3.1 + a * 20.0)) + 0.14 * sin((a + wob * 2.0) * 330.0 + 3.0 * sin(z * 1.7));
    float crack = exp(-pow((frac((a + wob) * 6.3 + colH) - 0.5) * (46.0 - 26.0 * dkT), 2.0)) * step(0.75 - 0.45 * dkT, frac(colH * 5.3 + floor((a + wob) * 6.3) * 0.37));
    crack *= 0.6 + 0.4 * sin(z * 2.3 + colH * 9.0);
    // Treated green-tan when new, silver-grey where the sun and rain have had it, the brown showing through in places.
    float3 pnew = float3(0.215, 0.19, 0.115) * (0.9 + 0.2 * colH);
    float3 psil = lerp(float3(0.245, 0.235, 0.215), float3(0.25, 0.19, 0.13), colH * 0.45 * (0.6 + 0.4 * blot));
    float3 wood = lerp(pnew, psil, saturate(dkT * 2.4) * (0.65 + 0.35 * sun));
    wood *= 0.72 + 0.42 * grain;
    crack *= 0.35 + 1.0 * dkT + 0.5 * dkD;
    wood = lerp(wood, float3(0.05, 0.045, 0.04), saturate(crack * 0.85));
    // E1: the stain band reaches Wet metres up (the lake's drawdown ring, the bay's tide and splash, the Gulf's surf),
    // ragged around the piling; it takes a season to show.
    float bandTop = wetM * (0.85 + 0.15 * sin(a * 9.0 + colH * 20.0));
    float bandK = saturate(1.0 - exp(-age * 3.0)) * (0.55 + 0.45 * saturate(dkT * 2.0 + dkD));
    float wet = (1.0 - smoothstep(bandTop * 0.7, bandTop, z)) * bandK;   // full up to 70% of the band, then the ragged top
    float under = 1.0 - smoothstep(-0.3, 0.05, z);     // below the water line: algae and mud
    // The stain: wet wood goes dark green-brown (the first stills read it too faintly against sunlit wood); a left
    // structure's slime greens the lowest part of it.
    wood = lerp(wood, wood * float3(0.30, 0.32, 0.25), wet * 0.9);
    float slime = (1.0 - smoothstep(-0.05, 0.12 + 0.25 * dkD, z + 0.04 * sin(a * 31.0 + colH * 9.0))) * (1.0 - under) * dkD * (0.6 + 0.4 * blot) * (1.0 - salt);
    wood = lerp(wood, float3(0.075, 0.095, 0.035), saturate(slime * 1.3));
    // Below: fresh water grows green-black algae and mud; salt water a crust of barnacles and oysters in the low band:
    // pale shells with dark gaps between them, 6 cm across (at 3.5 cm and no gaps the crust blurred into plain pale wood
    // a few metres off, Kemah's pier).
    float2 bc = float2(a, z) / 0.06;
    float bq = WHASH((floor(bc)) + float2(12.99, 78.23));
    float2 bj = float2(frac(bq * 17.3), frac(bq * 31.7)) - 0.5;   // each shell off-centre and its own size
    float shell = 1.0 - smoothstep(0.18 + 0.15 * frac(bq * 7.1), 0.30 + 0.18 * frac(bq * 7.1), length(frac(bc) - 0.5 - 0.3 * bj));
    float barn = salt * (1.0 - smoothstep(bandTop * 0.15, bandTop * 0.3, z)) * step(0.35 - 0.25 * saturate(dkT * 1.2), bq) * (0.6 + 0.4 * blot);
    wood = lerp(wood, float3(0.07, 0.085, 0.05) * (0.8 + 0.4 * blot), under * (0.55 + 0.35 * bandK) * (1.0 - 0.5 * salt));
    wood = lerp(wood, lerp(float3(0.06, 0.06, 0.05), float3(0.40, 0.39, 0.35) * (0.7 + 0.4 * bq), shell), saturate(barn));   // wet grey shells, dark between
    c = wood;
    r = lerp(lerp(lerp(r, 0.78, 1.0 - saturate(dkT * 3.0)), 0.75, wet * 0.6), 0.9, saturate(barn));   // damp, not glossy: at 0.55 the vertical faces mirrored the sky
    r = lerp(r, 0.5, saturate(slime));
    bump = float3((0.15 + 0.25 * dkT) * crack + 0.04 * sin((a + wob) * 140.0) + 0.6 * barn * (frac(bc.x) - 0.5) * shell, 0.6 * barn * (frac(bc.y) - 0.5) * shell, 0);
//@DOCK_PILE
}
else if (Pattern > 10.5 && Pattern < 11.5)
{
    // Texture loop, club docks (docs/texloop-dock): black polyethylene, the floats under the floating docks and the rub
    // strips along their edges (UV metres along the part, V up). The years (dkT) chalk it to a brownish grey in blotches
    // and rub pale scuffs into the strips where boats lie against them; in the water a slime line forms within a season
    // at the float's waterline, green-brown and thicker on a left dock (dkD), with dark growth below it and the lake's tan
    // silt dried on above.
    float z = WP.z * 0.01;
    float2 fq = uv / 0.12;
    float2 fqi = floor(fq), fqf = smoothstep(0.0, 1.0, frac(fq));
    float fn = lerp(lerp(WHASH((fqi) + float2(27.1, 61.7)), WHASH((fqi + float2(1, 0)) + float2(27.1, 61.7)), fqf.x),
                    lerp(WHASH((fqi + float2(0, 1)) + float2(27.1, 61.7)), WHASH((fqi + float2(1, 1)) + float2(27.1, 61.7)), fqf.x), fqf.y);
    float chalk = saturate(dkT * (0.45 + 0.9 * dkD) * (0.6 + 0.4 * sun) * (0.55 + 0.6 * blot + 0.35 * fn));
    c = lerp(c, float3(0.115, 0.108, 0.095), chalk);
    r = lerp(r, 0.88, chalk);
    // Scuffs: pale scratches along the strip, 10-40 cm long and a few millimetres wide, more each year.
    float sRow = floor(uv.y / 0.025);
    float sCell = floor(uv.x / 0.45 + frac(sRow * 0.37));
    float sh = WHASH(float2(sRow * 71.3 + sCell * 13.7, 7.0));
    float sU = frac(uv.x / 0.45 + frac(sRow * 0.37));
    float sV = frac(uv.y / 0.025) - 0.5 - 0.06 * sin(sU * 4.0 + sh * 9.0);
    float scuff = step(1.0 - 0.3 * saturate(dkT * 3.0), sh) * exp(-pow(sV / (0.08 + 0.1 * frac(sh * 7.0)), 2.0)) * smoothstep(0.0, 0.15, sU) * (1.0 - smoothstep(0.35 + 0.55 * frac(sh * 3.1), 0.45 + 0.55 * frac(sh * 3.1), sU)) * step(0.27, z);   // the rub strips (0.29-0.43 m), not the floats under them
    c = lerp(c, float3(0.15, 0.145, 0.135), scuff * 0.6);
    // The waterline: slime, then dark growth below, tan silt above.
    float slK = saturate(1.0 - exp(-age * 4.0)) * (0.45 + 0.55 * dkD);
    float fz = WHASH((floor(uv / 0.015)) + float2(12.99, 78.23));
    float lineTop = 0.04 + (0.05 + 0.12 * dkD) * (0.85 + 0.3 * fn);
    float slime = (1.0 - smoothstep(lineTop - 0.07, lineTop + 0.01, z + 0.02 * fz)) * smoothstep(-0.12, -0.02, z) * slK;
    float below = 1.0 - smoothstep(-0.12, -0.02, z);
    c = lerp(c, float3(0.085, 0.09, 0.04) * (0.8 + 0.4 * fn), saturate(slime * 1.2));
    c = lerp(c, float3(0.045, 0.05, 0.03), below * slK * (0.7 + 0.3 * dkD));
    float silt = (1.0 - smoothstep(lineTop, lineTop + 0.15 + 0.25 * dkD, z)) * step(lineTop, z) * dkD * (0.5 + 0.5 * fn);
    c = lerp(c, float3(0.24, 0.20, 0.145), saturate(silt * 0.7));
    r = lerp(r, 0.45, saturate(slime + below * slK));
    bump = float3(0.0, 0.2 * scuff * sign(sV), 0);
}
else if (Pattern > 9.5 && Pattern < 10.5)
{
    // Graphics G8: dock boxes and power pedestals (moulded white polyethylene and fibreglass): chalky, yellowed, with
    // grime collecting low down and green-grey mildew at the base, scuffed corners, and dark streaks run down from the lid.
    float lane = floor(uv.x / 0.09);
    float hl = WHASH(float2(lane * 41.3, 7.0));
    float runs = step(0.6, hl) * exp(-pow((frac(uv.x / 0.09) - 0.5) * 6.0, 2.0)) * saturate(uv.y / 0.6);
    // E1: polyethylene yellows and chalks with years in the sun; a neglected box greens at the base.
    c *= lerp(float3(1.0, 1.0, 1.0), float3(1.0, 0.95, 0.82), aged * (0.4 + 0.6 * sun));
    c *= float3(0.95, 0.92, 0.84) * (0.86 + 0.2 * blot);
    c = lerp(c, c * float3(0.5, 0.52, 0.45), saturate(saturate(1.0 - uv.y / 0.3) * (0.55 + 0.45 * (1.0 - care))));
    c = lerp(c, c * 0.6, runs * 0.7);
    r = saturate(r + 0.2 * blot);
}
else if (Pattern > 1.5 && Pattern < 2.5)
{
    float row = floor(uv.y / 0.14);
    float tab = frac(uv.x / 0.33 + 0.5 * fmod(row, 2.0));
    float b = WHASH(float2(row * 31.1 + floor(uv.x / 0.33) * 17.3, 7.0));
    c *= (0.85 + 0.2 * b) * (1.0 - 0.35 * step(0.96, tab)) * (1.0 - 0.3 * step(0.9, frac(uv.y / 0.14)));
}
else if (Pattern > 2.5 && Pattern < 3.5)
{
    float lap = frac(uv.y / 0.18);
    c *= 0.9 + 0.12 * lap;
    // Windows: a band at sill height, panes every 2.4 m (only on walls tall enough).
    float wx = frac(uv.x / 2.4), wy = uv.y;
    float win = step(0.25, wx) * step(wx, 0.75) * step(0.9, wy) * step(wy, 2.3) * Windows;
    c = lerp(c, float3(0.04, 0.05, 0.06), win);
    r = lerp(r, 0.08, win);
}
else if (Pattern > 4.15 && Pattern < 4.5)
{
    // Shore loop slice 1 (docs/shore-loop/rocks.md, Tools/shoreloop/cards/rock.json): quarried limestone riprap
    // (MI_World_Rock: the breakwater, the bridges' and the shores' riprap). The rocks' vertex colour (rock_kit.py) says
    // where each point is: VC.x open (1) or down in a hollow (0), VC.y the bed's weathered rind (1) or a fresh fracture
    // face (0), VC.z 1 on a face and toward 0 on an edge's worn crest. A mesh without colours reads white (open,
    // weathered, no edge). Detail is smooth value noise in the box UVs (metres) at 43, 11 and 3 cm with its slope as the
    // bump; the old lattice of hashed 11 cm cells read as squares on every face up close.
    float vOpen = VC.x, vRind = VC.y, vEdge = 1.0 - VC.z;
    float2 ra = uv * 2.3, rb = uv * 9.0, rc = uv * 31.0;
    float2 ia = floor(ra), ib = floor(rb), ic = floor(rc);
    float2 fa = frac(ra), fb = frac(rb), fc = frac(rc);
    float2 sa = fa * fa * (3.0 - 2.0 * fa), sb = fb * fb * (3.0 - 2.0 * fb), sc = fc * fc * (3.0 - 2.0 * fc);
    float a00 = WHASH((ia) + float2(12.99, 78.23)), a10 = WHASH((ia + float2(1, 0)) + float2(12.99, 78.23));
    float a01 = WHASH((ia + float2(0, 1)) + float2(12.99, 78.23)), a11 = WHASH((ia + float2(1, 1)) + float2(12.99, 78.23));
    float b00 = WHASH((ib) + float2(39.35, 11.13)), b10 = WHASH((ib + float2(1, 0)) + float2(39.35, 11.13));
    float b01 = WHASH((ib + float2(0, 1)) + float2(39.35, 11.13)), b11 = WHASH((ib + float2(1, 1)) + float2(39.35, 11.13));
    float c00 = WHASH((ic) + float2(73.16, 52.24)), c10 = WHASH((ic + float2(1, 0)) + float2(73.16, 52.24));
    float c01 = WHASH((ic + float2(0, 1)) + float2(73.16, 52.24)), c11 = WHASH((ic + float2(1, 1)) + float2(73.16, 52.24));
    float va = lerp(lerp(a00, a10, sa.x), lerp(a01, a11, sa.x), sa.y);
    float vb = lerp(lerp(b00, b10, sb.x), lerp(b01, b11, sb.x), sb.y);
    float vc = lerp(lerp(c00, c10, sc.x), lerp(c01, c11, sc.x), sc.y);
    // Slopes of the 11 and 3 cm noise (d/du, d/dv), for the bump: the grain of a broken face, a millimetre or two deep.
    float2 db = 6.0 * fb * (1.0 - fb) * 9.0, dc = 6.0 * fc * (1.0 - fc) * 31.0;
    float gbx = lerp(b10 - b00, b11 - b01, sb.y) * db.x, gby = lerp(b01 - b00, b11 - b10, sb.x) * db.y;
    float gcx = lerp(c10 - c00, c11 - c01, sc.y) * dc.x, gcy = lerp(c01 - c00, c11 - c10, sc.x) * dc.y;
    // Each stone its own shade: the breakwater's carry it (custom data 15); elsewhere a 1.5 m world noise stands in.
    float3 q = WP * 0.0067;
    float wq = 0.5 + 0.5 * sin(q.x * 2.1 + sin(q.y * 2.7 + q.z * 1.9)) * sin(q.y * 1.7 + sin(q.z * 2.3 + q.x * 1.1));
    float shade = lerp(0.88 + 0.22 * wq, 0.86 + 0.24 * frac(CD15 * 0.618 + 0.13), step(0.0, CD10));
    // Fresh fracture faces: the stone's own pale cream-grey, finely mottled. The weathered rind: greyer and a little
    // darker, blotched at the 43 cm scale, with dark crustose lichen (rosettes a few centimetres across, gathered where
    // the slow noise is high) and a few pale ones.
    // Riprap on a lake for decades: even the blast fractures have greyed (aged), blotchy at the 43 cm scale.
    float3 fresh = Color.rgb * float3(1.07, 1.05, 1.0) * (0.92 + 0.12 * vb) * (0.95 + 0.08 * vc);
    fresh = lerp(fresh, Color.rgb * float3(0.74, 0.74, 0.73) * (0.72 + 0.4 * va), saturate(0.3 + aged * 1.2) * 0.8);
    float3 rind = Color.rgb * float3(0.68, 0.67, 0.64) * (0.7 + 0.45 * va) * (0.9 + 0.16 * vb);
    float lich = smoothstep(0.62, 0.72, 0.55 * vb + 0.45 * vc) * smoothstep(0.45, 0.62, va);
    c = lerp(fresh, rind, vRind);
    // Buff iron staining in broad patches, and each stone a little warmer or greyer than its neighbours.
    c *= lerp(float3(1.0, 1.0, 1.0), float3(1.04, 0.93, 0.78), smoothstep(0.55, 0.85, va) * 0.45);
    float hueK = lerp(wq, frac(CD15 * 1.37 + 0.41), step(0.0, CD10));
    c *= lerp(float3(0.95, 0.97, 1.0), float3(1.04, 1.0, 0.92), hueK);
    c = lerp(c, float3(0.10, 0.10, 0.09), lich * (0.3 + 0.4 * vRind) * saturate(aged * 2.0));
    c = lerp(c, float3(0.60, 0.60, 0.56), smoothstep(0.8, 0.86, vc * 0.6 + vb * 0.4) * smoothstep(0.5, 0.7, 1.0 - va) * 0.6 * vRind);
    c *= shade;
    r = lerp(Rough - 0.03, Rough + 0.03, vRind);
    // Edges worn pale by knocks and the years; hollows dark with the lake's tan clay and grit washed into them.
    c = lerp(c, Color.rgb * 1.12 * shade, vEdge * 0.45);
    c = lerp(c, float3(0.24, 0.20, 0.14) * (0.8 + 0.4 * vb), (1.0 - vOpen) * 0.6);
    c *= 0.75 + 0.25 * vOpen;
    // Black run-off streaks on the rind (cyanobacteria): lanes a few centimetres wide, stretched downhill.
    float2 sh = float2((WP.x + WP.y * 0.7) * 0.06, zw * 1.6);
    float2 si = floor(sh), sf = frac(sh), ss = sf * sf * (3.0 - 2.0 * sf);
    float s00 = WHASH((si) + float2(27.6, 61.3)), s10 = WHASH((si + float2(1, 0)) + float2(27.6, 61.3));
    float s01 = WHASH((si + float2(0, 1)) + float2(27.6, 61.3)), s11 = WHASH((si + float2(1, 1)) + float2(27.6, 61.3));
    float streak = smoothstep(0.66, 0.86, lerp(lerp(s00, s10, ss.x), lerp(s01, s11, ss.x), ss.y)) * vRind * (0.6 + 0.4 * aged);
    // The lake's bands, from the pool (zw 0) up: under the water an olive-brown film of algae and silt, slicker; the lap
    // zone up to the stone's wet line (wetM, ragged) damp and darker with a tan clay stain, a green film in its lowest
    // hand's breadth, a pale dried scum line at its top. Above it, dry stone.
    float ringTop = wetM * (0.8 + 0.4 * va);
    // Mineral staining on porous faces and run-off into recessed seams.
    float deposit = smoothstep(0.39,0.83,0.55*va+0.30*vb+0.15*vc);
    float stain = (1.0-smoothstep(0.03,0.92,zw)) * (0.35+0.65*deposit);
    c *= lerp(float3(1,1,1),float3(0.43,0.49,0.42),stain);
    c *= (0.78+0.41*deposit) * (1.0-0.26*(1.0-vOpen)*vRind);
    float under = 1.0 - smoothstep(-0.06, 0.04, zw);
    float ringK = (1.0 - smoothstep(ringTop - 0.06, ringTop + 0.02, zw)) * (1.0 - under);
    c = lerp(c, c * 0.45, streak * (1.0 - smoothstep(-0.05, 0.1, ringTop - zw)) * 0.8);
    c = lerp(c, lerp(c * 0.5, float3(0.26, 0.21, 0.14), 0.5), ringK * (0.8 + 0.2 * vb));
    c = lerp(c, float3(0.50, 0.46, 0.36), exp(-pow((zw - ringTop - 0.015) / 0.025, 2.0)) * 0.35 * (1.0 - under));
    c = lerp(c, float3(0.13, 0.14, 0.08) * (0.8 + 0.4 * vb), (1.0 - smoothstep(0.02, 0.2, zw)) * (1.0 - under) * 0.65);
    c = lerp(c, float3(0.12, 0.12, 0.065) * (0.8 + 0.4 * va), under * 0.85);
    r = lerp(r, 0.62, ringK);
    r = lerp(r, 0.45, under);
    // Relief: the grain (3 cm) on fresh faces, softer and broader (11 cm) on the rind.
    float amp = lerp(0.0023, 0.00165, vRind);
    bump = float3((gcx * amp + gbx * 0.0022 * vRind) * 0.85, (gcy * amp + gby * 0.0022 * vRind) * 0.85, 0.0) * (1.0 - under * 0.6);
}
else if (Pattern > 3.5 && Pattern < 4.15)
{
    // Concrete: smooth blotches, darker run-off streaks down from the top, form-tie lines every 1.2 m.
    float streak = WHASH(float2(floor(uv.x * 3.0) * 91.3, 7.0)) * saturate(1.0 - frac(uv.y * 0.25));
    float form = 1.0 - 0.06 * step(0.97, frac(uv.y / 1.2));
    c *= (0.86 + 0.22 * blot) * (1.0 - 0.12 * streak) * form * (0.97 + 0.06 * n);
    // E1: bulkheads and bridge piers carry the water's ring up to Wet metres: dark and green on the lake, darker with a
    // pale salt line at its top on salt water. Buildings stand well above it.
    float ringTop = wetM * (0.9 + 0.1 * sin(WP.x * 0.013 + WP.y * 0.017));
    float ringK = (1.0 - smoothstep(ringTop - 0.08, ringTop, zw)) * smoothstep(-1.5, -0.2, zw) * (0.55 + 0.45 * blot) * (0.6 + 0.4 * aged);
    c = lerp(c, c * lerp(float3(0.55, 0.6, 0.5), float3(0.5, 0.48, 0.45), salt), ringK);
    c = lerp(c, float3(0.78, 0.77, 0.73), salt * exp(-pow((zw - ringTop + 0.03) / 0.03, 2.0)) * 0.6 * (0.6 + 0.4 * aged));
    // Near-shore phase 3 (audit item 6): a bridge's weathering, from UV1 (BuildBridgeGeometry; the house kit's concrete
    // is 0, 0; y holds -1000 - the part). Deck (y 1, x the spacings along it): water from each joint over a pier stains a dark band about a metre
    // wide down the fascia and the girders, ragged along its length, rust-brown at its core; the slab carries a general
    // grime that is heavier toward the bottom edge. Columns (y 2, x their height): streaks run down from the cap, each
    // lane its own length, and the ring at the water is deeper and greener. Caps (y 3): grimed, darkest at their foot.
    // (The flags sit at -1000 and below: an imported mesh with one UV set reads its UV0 here, metres, never that low.)
    float flag = -1000.0 - UV1.y;
    if (flag > 3.5 && flag < 4.5)
    {
        // Texture loop, club docks (docs/texloop-dock): the launch ramp (MarinaActor tags its slab; U down the ramp from
        // its top, V across, metres). Grooves across it every 6 cm for grip; trailer tyres darken two lanes; below the
        // water and a little above it the concrete grows a slick green-brown film within a season (most on a left ramp,
        // dkD) and the lake's silt dries on above that.
        float gr = frac(uv.x / 0.06);
        float gRes = 1.0 - smoothstep(0.01, 0.025, length(fwidth(uv)));
        float groove = lerp(0.2, 1.0 - smoothstep(0.08, 0.2, abs(gr - 0.5)), gRes);
        c *= 1.0 - (0.35 - 0.1 * dkT) * groove;
        c *= 1.0 - 0.3 * (1.0 - smoothstep(0.0, 0.25, zw)) * saturate(1.0 - exp(-age * 3.0));   // damp above the water
        float lane = exp(-pow((abs(uv.y - 0.5 * 5.0) - 0.85) / 0.22, 2.0));
        c *= 1.0 - (0.08 + 0.22 * dkT) * lane * (0.7 + 0.3 * blot);
        float rampK = saturate(1.0 - exp(-age * 3.0)) * (0.4 + 0.6 * dkD);
        float slick = (1.0 - smoothstep(0.05, 0.2 + 0.35 * dkD, zw)) * rampK * (0.75 + 0.25 * blot);
        c = lerp(c, float3(0.11, 0.12, 0.05) * (0.75 + 0.5 * blot), saturate(slick));
        float siltK = (1.0 - smoothstep(0.3, 1.2 + 0.8 * dkD, zw)) * step(0.05, zw) * dkD * (0.4 + 0.6 * blot);
        c = lerp(c, float3(0.30, 0.25, 0.18), saturate(siltK * 0.6));
        r = lerp(r, 0.4, saturate(slick));
        bump = float3(0.5 * (smoothstep(0.3, 0.5, gr) - smoothstep(0.5, 0.7, gr)) * (1.0 - 0.4 * dkT) * gRes, 0, 0);
    }
    if (flag > 0.5 && flag < 3.5)
    {
        float lane = floor(uv.x * 2.5);
        float hl = WHASH(float2(lane * 57.31, 7.0)), hl2 = WHASH(float2(lane * 13.7 + 3.1, 7.0));
        if (flag < 1.5)
        {
            float f = frac(UV1.x);
            float dj = min(f, 1.0 - f) * 30.0;                                   // metres from the joint (about)
            float joint = exp(-pow(dj / (0.6 + 0.5 * blot), 2.0)) * (0.75 + 0.25 * hl);
            c = lerp(c, c * float3(0.42, 0.38, 0.33), joint);
            c = lerp(c, float3(0.24, 0.17, 0.11), joint * joint * 0.35);
            c *= 0.9 - 0.08 * blot;
            r = lerp(r, 0.6, joint * 0.5);
        }
        else if (flag < 2.5)
        {
            float below = UV1.x - uv.y;
            float run = step(0.35, hl) * saturate(1.0 - below / (1.5 + 5.0 * hl2)) * saturate(below / 0.15);
            c = lerp(c, c * float3(0.5, 0.47, 0.42), run * 0.7);
            float deep = (1.0 - smoothstep(ringTop + 0.3, ringTop + 0.6, zw)) * smoothstep(-1.5, -0.2, zw);
            c = lerp(c, c * float3(0.42, 0.48, 0.36), deep * 0.6);
            c *= 0.9 - 0.1 * blot;
        }
        else
        {
            c *= (0.78 - 0.1 * blot) * lerp(0.7, 1.0, saturate(uv.y / 1.1));
        }
    }
}
else if (Pattern > 4.5 && Pattern < 5.5)
{
    // Weathered steel (texture loop, rust lane: Tools/texloop/cards/rust.json "world"; port docs/texloop-rust/scripts/
    // worldport.py). Bare steel (Metallic over 0.4: dock cleats, rails, ladders, lamp posts) dulls within three years and,
    // on a left structure, blooms white; painted steel (trailers, platforms, barges) fades. Both then rust in patches with
    // the years and the neglect (more on salt): bare about 1.5% at 6 years half kept, 3% on a kept 30-year-old, a quarter
    // when left; paint holds a little longer (0.6%, 1.5%, 16%), the cover measured on CC0 rusty and painted-metal scans.
    // The patches come from three octaves in the part's own metres (8, 2.2 and 0.7 cm) over the 1.4 m blot; where a pixel
    // grows past the 2.2 cm octave the pattern gives way to its expected cover, so far steel holds its share of rust
    // without shimmer. Thin weeps run down from seams every 0.67 m. Rust is no metal (Met).
    bool wsBare = Metal > 0.4;
    float wsK = saturate(saturate((age - 1.0) / 14.0) * (1.0 - 0.7 * care) * (1.0 + 0.5 * salt));
    float wsFw = max(length(fwidth(uv)), 1e-6);                                // metres per pixel
    float wsF1 = 1.0 - smoothstep(0.011, 0.033, wsFw), wsF2 = 1.0 - smoothstep(0.0035, 0.0105, wsFw);
    float2 wq = uv / 0.08, wqi = floor(wq), wqf = smoothstep(0.0, 1.0, frac(wq));
    float wsN0 = lerp(lerp(WHASH((wqi) + float2(53.3, 19.1)), WHASH((wqi + float2(1, 0)) + float2(53.3, 19.1)), wqf.x),
                      lerp(WHASH((wqi + float2(0, 1)) + float2(53.3, 19.1)), WHASH((wqi + float2(1, 1)) + float2(53.3, 19.1)), wqf.x), wqf.y);
    wq = uv / 0.022; wqi = floor(wq); wqf = smoothstep(0.0, 1.0, frac(wq));
    float wsN1 = lerp(lerp(WHASH((wqi) + float2(27.1, 61.7)), WHASH((wqi + float2(1, 0)) + float2(27.1, 61.7)), wqf.x),
                      lerp(WHASH((wqi + float2(0, 1)) + float2(27.1, 61.7)), WHASH((wqi + float2(1, 1)) + float2(27.1, 61.7)), wqf.x), wqf.y);
    wq = float2(uv.x * 0.8 - uv.y * 0.6, uv.x * 0.6 + uv.y * 0.8) / 0.007; wqi = floor(wq); wqf = smoothstep(0.0, 1.0, frac(wq));
    float wsN2 = lerp(lerp(WHASH((wqi) + float2(41.3, 17.7)), WHASH((wqi + float2(1, 0)) + float2(41.3, 17.7)), wqf.x),
                      lerp(WHASH((wqi + float2(0, 1)) + float2(41.3, 17.7)), WHASH((wqi + float2(1, 1)) + float2(41.3, 17.7)), wqf.x), wqf.y);
    float wsF = 0.5 + 0.7 * (wsN0 - 0.5) + 0.35 * (wsN1 - 0.5) + 0.15 * (wsN2 - 0.5) * wsF2 + 0.25 * (blot - 0.5);
    float wsT = wsBare ? 0.867 - 0.346 * pow(wsK, 1.5) : 0.961 - 0.359 * wsK;
    float wsOn = step(0.02, wsK);
    float wsRust = lerp(smoothstep(0.36, -0.47, wsT - 0.5 - 0.25 * (blot - 0.5)), smoothstep(wsT, wsT + 0.06, wsF), wsF1) * wsOn;
    float wsHalo = smoothstep(wsT - 0.07, wsT, wsF) * (1.0 - wsRust) * wsOn * wsF1;
    if (wsBare)
    {
        float wsDull = saturate(age / 3.0);
        c = lerp(c, float3(0.30, 0.31, 0.31), 0.6 * wsDull);
        c *= 0.93 + 0.14 * (0.6 * wsN1 + 0.4 * wsN2) * wsF1 + 0.07 * (1.0 - wsF1);
        float wsBloom = wsDull * (1.0 - care) * saturate((0.6 * wsN0 + 0.4 * wsN1) * 3.0 - 1.7) * wsF1;
        c = lerp(c, float3(0.55, 0.55, 0.53), 0.6 * wsBloom);
        Met *= 1.0 - 0.8 * wsBloom;
        r = lerp(r, 0.6, wsDull);
    }
    else
    {
        c *= (0.9 + 0.2 * blot) * (1.0 + 0.12 * aged * sun);      // E1: the paint fades where it faces the sun
    }
    float wsLane = floor(uv.x * 1.5);
    float wsH = WHASH(float2(wsLane * 91.7, 7.0)), wsH2 = WHASH(float2(wsLane * 17.3 + 7.0, 7.0));
    float wsDx = (frac(uv.x * 1.5) - (0.3 + 0.4 * wsH2)) / 1.5, wsFy = frac(uv.y * 0.35 + wsH);
    float wsW = 0.012 + 0.018 * wsH2, wsWe = sqrt(wsW * wsW + 2.25 * wsFw * wsFw);
    float wsRun = step(1.0 - 0.5 * wsK - 0.15 * salt, wsH) * (wsW / wsWe) * exp(-wsDx * wsDx / (wsWe * wsWe))
                * saturate(1.0 - wsFy / (0.2 + 0.5 * wsH2)) * smoothstep(0.0, 0.01, wsFy) * saturate(wsK * 2.0) * 0.8;
    c = 0.5 * lerp(c, float3(0.11, 0.033, 0.011), wsRun) + 0.5 * c * pow(float3(0.149, 0.045, 0.017), wsRun);   // dye and deposit
    c = lerp(c, float3(0.24, 0.12, 0.05), 0.45 * wsHalo);
    float3 wsCol = lerp(float3(0.075, 0.024, 0.010), float3(0.256, 0.071, 0.020),
                        saturate(1.3 - (wsF - wsT) / 0.18) * (0.4 + 0.6 * wsN2 * wsF1 + 0.3 * (1.0 - wsF1)));
    c = lerp(c, wsCol, wsRust);
    r = lerp(r, 0.85, max(wsRust, max(0.5 * wsHalo, wsRun)));
    Met *= saturate(1.0 - wsRust - 0.4 * wsHalo - wsRun);
}
else if (Pattern > 7.5)
{
    // Graphics G6: a ship's topsides (UV: x along the hull; the FBX import flips V, so height above the waterline is 1 - y).
    // Rust weeps from the deck edge and the scuppers in streaks of their own lengths; fender and tug scrapes along the
    // waterline band; blotchy fading.
    uv.y = 1.0 - uv.y;
    float lane = floor(uv.x * 0.9);
    float hl = WHASH(float2(lane * 91.7, 7.0)), hl2 = WHASH(float2(lane * 17.3 + 7.0, 7.0));
    float src = 10.4 + 3.0 * hl2;
    float len = 3.0 + 8.0 * hl;
    float wx = frac(uv.x * 0.9);
    float thin = exp(-pow((wx - 0.5) * (9.0 + 12.0 * hl2), 2.0));
    float below = src - uv.y;
    float weep = step(0.35, hl) * thin * saturate(below / 0.3) * pow(saturate(1.0 - below / len), 0.7);
    // The deck edge itself: a band of rust and chipped paint where the mooring lines and the sea work it.
    float edge = saturate(1.0 - abs(uv.y - (src + 0.3)) / 0.6) * (0.4 + 0.6 * blot);
    c *= 0.86 + 0.24 * blot;
    c = lerp(c, float3(0.32, 0.14, 0.05), saturate(weep * 0.9 + 0.5 * edge + 0.15 * saturate(blot - 0.7)));
    float band = saturate(1.0 - abs(uv.y - 2.0) / 1.6) * step(0.75, WHASH(float2(floor(uv.x * 0.12) * 12.1, 7.0)));
    c = lerp(c, float3(0.22, 0.20, 0.18), band * 0.6 * blot);
    r = lerp(r, 0.75, weep);
}
else if (Pattern > 5.5)
{
    // Asphalt: aggregate speckle, oil down the lane centres, a solid edge line and 3 m dashes every 12 m between lanes.
    c *= 0.85 + 0.3 * n;
    float lane = frac((uv.x - 0.6) / 3.6);
    c *= 1.0 - 0.15 * exp(-pow((lane - 0.5) * 6.0, 2.0));
    float edge = step(0.3, uv.x) * step(uv.x, 0.45);
    float dash = step(abs(lane - 0.0) * 3.6, 0.07) * step(frac(uv.y / 12.0), 0.25) * step(1.0, uv.x);
    c = lerp(c, float3(0.75, 0.74, 0.70), saturate(edge + dash));
}
else if (Pattern > 6.5)
{
    // Riprap: blocks about a metre across (jittered cells), each its own shade of granite or limestone, dark gaps between,
    // darker and greener toward the water (UV.y 0 at the toe).
    float2 q = uv * 1.1;
    float2 cell = floor(q);
    float best = 9.0, second = 9.0;
    float shade = 0.0;
    for (int j = -1; j <= 1; j++)
        for (int i = -1; i <= 1; i++)
        {
            float2 g = cell + float2(i, j);
            float2 o = float2(WHASH((g) + float2(127.1, 311.7)), WHASH((g) + float2(269.5, 183.3)));
            float d = length(g + o - q);
            if (d < best) { second = best; best = d; shade = frac(o.x * 7.3 + o.y * 3.1); }
            else if (d < second) second = d;
        }
    float gap = 1.0 - smoothstep(0.02, 0.12, second - best);
    c *= (0.7 + 0.5 * shade) * (0.9 + 0.2 * blot);
    c = lerp(c, c * 0.25, gap);
    c = lerp(c * float3(0.55, 0.6, 0.45), c, saturate(uv.y / 2.5));
}
//@DOCK_FITTINGS
Out = r;
// docs/wet-world/: build_world_surface pastes wet_world.py's SURFACE in place of the next line.
//@WET_SURFACE
Emit = float3(0, 0, 0);
if (Pattern > 2.5 && Pattern < 3.5)
{
    // Some windows lit at night, warm.
    float wx = frac(uv.x / 2.4), wy = uv.y;
    float win = step(0.25, wx) * step(wx, 0.75) * step(0.9, wy) * step(wy, 2.3) * Windows;
    float lit = step(0.45, WHASH(float2(floor(uv.x / 2.4) * 37.7, 7.0)));
    Emit = float3(1.0, 0.72, 0.42) * 6.0 * win * lit * Night;
}
Emit += c * Glow * Night;
Nrm = normalize(float3(-bump.x, -bump.y, 1.0));
return c;
"""


# Wet world (docs/wet-world/): the generated world's surfaces in the rain. How much a face looks up comes from position
# derivatives (VertexNormalWS isn't world space on Nanite instances in a Custom node); either side counts (two-sided parts).
WET_SURFACE = """// Wet world (docs/wet-world/, wet_world.py SURFACE): decks, roads and roofs darken and gloss in rain, walls darken a little.
{
    float3 wtGn = normalize(cross(ddy(WP), ddx(WP)));
    float wtUp = saturate(abs(wtGn.z) * 1.4 - 0.4);
    float wtGlow = Glow > 0.0 ? 1.0 : 0.0;
    float3 col = c;
    float rough = Out;
""" + W.SURFACE + """
    c = col;
    Out = rough;
}
"""


# Detail is compiled into a separate master so legacy locations and lower tiers pay no texture cost.
DOCK_FOLDER = WORLD_FOLDER + "/Docks"
DOCK_MAPS = ("TimberColor", "SurfaceNormal", "SurfaceMask")
DOCK_JOISTS = """
    // UV1.y is negative on individual planks. The real edges replace both painted seams.
    if (UV1.y < 0.0)
    {
        float inset = min(0.075, UV1.x * 0.2);
        float spanWidth = max(0.01, UV1.x - 2.0 * inset);
        float bays = max(1.0, ceil(spanWidth / 0.4 - 0.001));
        float screwX = (uv.x - inset) / spanWidth;
        float joist = clamp(round(screwX * bays), 0.0, bays);
        jx = 0.5 + (screwX - joist / bays) * spanWidth / 0.4;
        gap = 0.0;
        buttMask = 0.0;
    }
"""
DOCK_DECK = """
    // Sample the interiors of the nine photographed planks. The mesh owns the joints, not the scan.
    // Gradients follow each board even when a pixel quad straddles two different source strips.
    float pick = frac(pb * 13.31 + UV1.y * 0.618034);
    float row = floor(pick * 9.0);
    // Typed literals keep the conditional expressions single precision on Metal.
    float mid = row < 0.5f ? 0.067f : (row < 1.5f ? 0.193f : (row < 2.5f ? 0.312f :
                (row < 3.5f ? 0.423f : (row < 4.5f ? 0.524f : (row < 5.5f ? 0.635f :
                (row < 6.5f ? 0.748f : (row < 7.5f ? 0.850f : 0.950f)))))));
    float2 scaleBoard = float2(0.667, 0.55);
    float2 stBoard = float2(uv.x * scaleBoard.x + frac(17.3 * pick), mid + (fv - 0.46) * 0.0825);
    float2 gx = ddx(uv) * scaleBoard, gy = ddy(uv) * scaleBoard;
    float3 scan = Texture2DSampleGrad(TimberColor, TimberColorSampler, stBoard, gx, gy).rgb;
    float2 relief = Texture2DSampleGrad(SurfaceNormal, SurfaceNormalSampler, stBoard, gx, gy).rg * 2.0 - 1.0;
    float matte = Texture2DSampleGrad(SurfaceMask, SurfaceMaskSampler, stBoard, gx, gy).r;
    // Fade the scan before lower mips start averaging neighbouring rows and their dark seams.
    float resolved = 1.0 - smoothstep(0.02, 0.075, max(length(gx), length(gy)));
    float face = (1.0 - max(gap, buttMask)) * (1.0 - max(scr, drop)) * resolved;
    float endDist = min(uv.x, abs(UV1.x - uv.x));
    float endWear = (1.0 - smoothstep(0.0, 0.085, endDist)) * step(0.01, UV1.x);
    float3 fiber = scan * float3(5.1, 8.7, 17.5);
    float lightness = dot(fiber, float3(0.27, 0.60, 0.13));
    float3 tone = lerp(float3(1.08,0.91,0.73), float3(0.94,0.98,1.02), saturate(silvering + pick * 0.42));
    c *= lerp(1.0, clamp(lerp(fiber, lightness.xxx, 0.8) * tone, 0.16, 2.0)
              * (0.76 + 0.32 * pick) * (1.0 - endWear * 0.3), face);
    bump.xy -= relief * face * (0.66 + 0.22 * dkT);
    r = saturate(r + face * (0.8 * (matte - 0.86) - 0.09 + 0.08 * endWear));
    // Recess and worn centre of each paired screw.
    float ds = length(float2(sx,sy));
    float recess = (1.0 - smoothstep(0.008,0.012,ds)) * smoothstep(0.004,0.007,ds) * resolved;
    c *= 1.0 - 0.55 * recess;
    r = lerp(r, 0.38, scr * (1.0 - recess));
    Met = max(Met, scr * (1.0 - recess) * 0.64);
"""
DOCK_PILE = """
    // Cylinder U is arc length. Two full repeats close at the seam. Beam U follows the span.
    bool upright = UV1.x > 0.01;
    float2 stWood = upright ? float2(uv.x / (3.141593 * max(0.01, UV1.x)), uv.y * 1.17)
                            : uv.yx * float2(1.9, 1.17);
    stWood += frac(UV1.y * float2(0.371,0.719));
    float3 scan = Texture2DSample(TimberColor, TimberColorSampler, stWood).rgb;
    float2 relief = Texture2DSample(SurfaceNormal, SurfaceNormalSampler, stWood).rg * 2.0 - 1.0;
    float matte = Texture2DSample(SurfaceMask, SurfaceMaskSampler, stWood).r;
    float lum = dot(scan, float3(1.9,4.8,1.2));
    float3 fibers = clamp(scan * float3(6.7,8.1,10.2), 0.08, 2.2);
    if (!upright)
    {
        // Replace the vertical checks on horizontal walers.
        c = Color.rgb * float3(0.80,0.74,0.67) * (0.7 + 0.3 * blot);
        bump.xy = 0;
    }
    c *= fibers * (0.83 + 0.17 * care);
    bump.xy -= (upright ? relief : relief.yx) * 0.72;
    r = clamp(r + (matte - 0.51) * 0.77 - 0.105, 0.35, 0.98);
    if (UV1.x < -1.5)
    {
        // Light falls off rapidly inside the narrow drainage joint.
        c *= lerp(0.12, 0.92, smoothstep(0.026, 0.040, uv.y));
        bump.xy *= 0.35;
    }
    else if (UV1.x < -0.5)
    {
        // Exposed end cut. Offset the pith outside each face and filter the rings at a distance.
        float2 cut = uv - float2(0.14 * frac(UV1.y * 0.372), -0.03 - 0.1 * frac(UV1.y * 0.179));
        float phase = length(cut) * 1170.0 + 0.9 * lum;
        float growth = sin(phase) * (1.0 - smoothstep(1.0, 3.1, fwidth(phase)));
        c = float3(0.31,0.20,0.112) * (0.6 + 0.36 * saturate(lum) + 0.14 * growth);
        bump.xy = relief * 0.29 + normalize(cut) * growth * 0.07;
    }
    if (upright)
    {
        float level = (WP.z - WaterZ) * 0.01;
        float wick = level + 0.045 * (lum - 1.0) + 0.018 * sin(stWood.x * 12.56637);
        float damp = 1.0 - smoothstep(0.025,0.155,wick);
        float crust = (1.0 - smoothstep(0.003,0.027,abs(wick - 0.17))) * saturate(lum - 0.35);
        c = lerp(c, float3(0.43,0.37,0.27), crust * (0.28 + 0.35 * salt));
        c *= lerp(1.0, float3(0.39,0.55,0.32), damp * (0.58 + 0.42 * dkD));
        r = lerp(r, 0.39 + 0.16 * matte, damp);
        // Polished rope track above the splash zone with darker compressed edges.
        float track = abs(level - 0.74 - 0.14 * colH - 0.023 * sin(stWood.x * 3.141593));
        float polish = (1.0 - smoothstep(0.015,0.049,track)) * dkT;
        c = lerp(c, fibers * float3(0.39,0.29,0.18), polish * 0.65);
        r = lerp(r,0.44,polish);
        bump.xy *= 1.0 - 0.48 * polish;
    }
"""
DOCK_FITTINGS = """
if (Pattern < 0.5 || abs(Pattern - 5.0) < 0.5 || Pattern > 10.5)
{
    bool steel = abs(Pattern - 5.0) < 0.5;
    float2 finishUV = uv * (steel ? 4.0f : 2.2f);
    float2 relief = Texture2DSample(SurfaceNormal, SurfaceNormalSampler, finishUV).rg * 2.0 - 1.0;
    bump.xy -= relief * (steel ? 0.62f : 0.87f);
    if (steel)
    {
        float pits = Texture2DSample(SurfaceMask, SurfaceMaskSampler, finishUV).r;
        c *= 0.7 + 0.45 * pits + 0.16 * blot;
        r = saturate(r + 0.34 * (pits - 0.55) - 0.08);
    }
    else
    {
        // Short pale hull transfers and burnished streaks across the black rub rail.
        float2 streakUV = uv * float2(2.7,38.0);
        float cut = WHASH(floor(streakUV) + float2(18.3,31.7));
        float smear = smoothstep(0.76,0.98,cut) * saturate(1.0 - 2.0 * abs(frac(streakUV.x) - 0.5))
                    * saturate(1.0 - 3.0 * abs(frac(streakUV.y) - 0.5) + relief.y);
        smear *= 1.0 - smoothstep(0.25, 1.0, fwidth(streakUV.y));
        c = lerp(c, float3(0.33,0.32,0.26), smear * dkT);
        r = saturate(r - 0.18 * smear + 0.12 * relief.x);
    }
}
"""


def build_marina_surfaces():
    src = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "Inputs", "marina-surfaces")

    def timber(base):
        return [scan_texture("T_" + base + "_" + suffix, os.path.join(src, base + "_" + suffix + "_2k.jpg"),
                             DOCK_FOLDER, kind)
                for suffix, kind in (("diff", "color"), ("nor_dx", "normal"), ("rough", "mask"))]

    boards, posts = timber("wood_planks"), timber("rough_wood")
    def fitting(material):
        return [boards[0], unreal.load_asset("/Game/Boats/Detail/T_Detail_" + material + "_N"),
                unreal.load_asset("/Game/Boats/Detail/T_Detail_Metal_M")]
    rubber = fitting("Rubber")
    make_kit_surface({"Decking": boards, "Pilings": posts, "Steel": fitting("Metal"), "Tyre": rubber, "Floats": rubber})
    unreal.log("Marina surfaces complete")


def build_world_surface():
    make_kit_surface()


def make_kit_surface(dock=None):
    folder = DOCK_FOLDER if dock else WORLD_FOLDER
    if dock:
        name = "M_MarinaSurface"
        path = f"{folder}/{name}"
        if unreal.EditorAssetLibrary.does_asset_exist(path):
            mat = unreal.load_asset(path)
            MEL.delete_all_material_expressions(mat)
        else:
            mat = ASSETS.create_asset(name, folder, unreal.Material, unreal.MaterialFactoryNew())
        mat.set_editor_property("used_with_instanced_static_meshes", True)
        mat.set_editor_property("used_with_nanite", True)
    else:
        mat = world_material("M_WorldSurface")
    mat.set_editor_property("used_with_static_lighting", False)
    uv = node(mat, unreal.MaterialExpressionTextureCoordinate, -900, 0)
    color = vector(mat, "Color", (0.6, 0.6, 0.58, 1), -900, 100)
    rough = scalar(mat, "Roughness", 0.8, -900, 200)
    pattern = scalar(mat, "Pattern", 0.0, -900, 300)
    windows = scalar(mat, "Windows", 0.0, -900, 400)
    metal = scalar(mat, "Metallic", 0.0, -900, 500)
    glow = scalar(mat, "Glow", 0.0, -900, 600)
    night = node(mat, unreal.MaterialExpressionCollectionParameter, -900, 700)
    night.set_editor_property("collection", world_collection())
    night.set_editor_property("parameter_name", "Night")
    F1 = unreal.CustomMaterialOutputType.CMOT_FLOAT1
    code = WORLD_SURFACE_CODE.replace("//@WET_SURFACE", WET_SURFACE)
    extra = {}
    if dock:
        blocks = {
            "BOARD_CUT": "if (UV1.y < 0.0) piece = 0.0;",
            "DOCK_JOISTS": DOCK_JOISTS, "DOCK_DECK": DOCK_DECK, "DOCK_PILE": DOCK_PILE, "DOCK_FITTINGS": DOCK_FITTINGS,
            "TIMBER_ID": "if (UV1.x > 0.01 && (Pattern == 9.0 || Pattern == 1.0)) wcell = float2(UV1.y, 7.0);",
            "PILE_ID": "if (UV1.x > 0.01) colH = wh2;",
        }
        for name, block in blocks.items():
            marker = "//@" + name
            if code.count(marker) != 1:
                raise ValueError(f"Expected one {marker} hook in the world surface")
            code = code.replace(marker, block)
        extra["WaterZ"] = node(mat, unreal.MaterialExpressionCollectionParameter, -1300, 1950,
                               collection=world_collection(), parameter_name="WaterZ")
        sampler = unreal.MaterialSamplerType
        types = (sampler.SAMPLERTYPE_COLOR, sampler.SAMPLERTYPE_NORMAL, sampler.SAMPLERTYPE_MASKS)
        for i, pin in enumerate(DOCK_MAPS):
            extra[pin] = node(mat, unreal.MaterialExpressionTextureObjectParameter, -1300, 2100 + 230 * i,
                              parameter_name=pin, texture=dock["Decking"][i], sampler_type=types[i])
    c = custom(mat, HASH12_HLSL + code, ["UV", "Color", "Rough", "Pattern", "Windows", "Glow", "Night", "WP", "Site", "UV1", "Metal", "VC", "Wetness"] + [f"CD{k}" for k in range(10, 16)] + list(extra),
               unreal.CustomMaterialOutputType.CMOT_FLOAT3, -500, 100,
               extra_outputs=[("Out", F1), ("Emit", unreal.CustomMaterialOutputType.CMOT_FLOAT3), ("Nrm", unreal.CustomMaterialOutputType.CMOT_FLOAT3), ("Met", F1)])
    connect(node(mat, unreal.MaterialExpressionWorldPosition, -900, 800), "", c, "WP")
    for pin, source in extra.items():
        connect(source, "", c, pin)
    connect(glow, "", c, "Glow")
    connect(night, "", c, "Night")
    site = node(mat, unreal.MaterialExpressionCollectionParameter, -900, 900)
    site.set_editor_property("collection", world_collection())
    site.set_editor_property("parameter_name", "Site")
    connect(site, "", c, "Site")
    for k in range(10, 16):   # E1's wear seed (FWearSeed, docs/environment-1); -1 = none: the baked tiles hash their own
        connect(node(mat, unreal.MaterialExpressionPerInstanceCustomData, -1100, 1000 + 60 * k, data_index=k, const_default_value=-1.0), "", c, f"CD{k}")
    connect(uv, "", c, "UV")
    connect(node(mat, unreal.MaterialExpressionTextureCoordinate, -900, -100, coordinate_index=1), "", c, "UV1")   # bridge weathering
    connect(node(mat, unreal.MaterialExpressionVertexColor, -900, -200), "", c, "VC")   # the rocks' open/rind/edge (rock_kit.py)
    connect(wetness_param(mat, -900, -300), "", c, "Wetness")
    connect(color, "RGBA", c, "Color")
    connect(rough, "", c, "Rough")
    connect(pattern, "", c, "Pattern")
    connect(windows, "", c, "Windows")
    MEL.connect_material_property(c, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(c, "Out", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.connect_material_property(c, "Emit", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.connect_material_property(c, "Nrm", unreal.MaterialProperty.MP_NORMAL)
    connect(metal, "", c, "Metal")
    MEL.connect_material_property(c, "Met", unreal.MaterialProperty.MP_METALLIC)   # rust lane: rust is no metal
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    # Instances for the world kit's static meshes (slot name -> MI_World_<slot>); updated in place like the boat library.
    for slot, (col, rough, pattern, windows, metallic, *rest) in WORLD_LIBRARY.items():
        if dock and slot not in dock:
            continue
        name = f"MI_Marina_{slot}" if dock else f"MI_World_{slot}"
        path = f"{folder}/{name}"
        mi = unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else \
            ASSETS.create_asset(name, folder, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        MEL.set_material_instance_parent(mi, mat)
        MEL.set_material_instance_vector_parameter_value(mi, "Color", unreal.LinearColor(col[0], col[1], col[2], 1.0))
        MEL.set_material_instance_scalar_parameter_value(mi, "Roughness", rough)
        MEL.set_material_instance_scalar_parameter_value(mi, "Pattern", pattern)
        MEL.set_material_instance_scalar_parameter_value(mi, "Windows", windows)
        MEL.set_material_instance_scalar_parameter_value(mi, "Metallic", metallic)
        MEL.set_material_instance_scalar_parameter_value(mi, "Glow", rest[0] if rest else 0.0)
        if dock:
            for pin, tex in zip(DOCK_MAPS, dock[slot]):
                MEL.set_material_instance_texture_parameter_value(mi, pin, tex)
        MEL.update_material_instance(mi)
        unreal.EditorAssetLibrary.save_loaded_asset(mi)


# Wide World Rendering PR 1 (docs/world-far): the far coast ring's land, 8 to 40 km out (Tools/terrain/build_far_ring.py,
# UWorldKitLibrary::BakeFarRing). The world position offset: the earth's curvature as CURVATURE_CODE (the water's), the land
# buried under the water inside the hand-over (InnerCm less 200 m), and UnderCm lower where the near terrain may also be
# drawn (to BandCm, back up over 1.5 km), so the near terrain wins there. FarRing::OffsetZ mirrors it (keep them in step).
FAR_LAND_WPO = """
float2 d2 = (WP - Cam).xy;
float d = length(d2);
float drop = dot(d2, d2) / (2.0 * 7.433e8);
float buried = d < InnerCm - 20000.0 ? 1.0 : 0.0;
float bury = max(WP.z - (-6000.0), 0.0);
float under = 200.0 * (1.0 - smoothstep(BandCm, BandCm + 150000.0, d));
return float3(0.0, 0.0, -drop - lerp(under, bury, buried));
"""

# The colour: M_Terrain's palette (LakeTerrainActor::BuildChunk's vertex colours: grass, woods, the low flats, rock on
# slopes, sand at the beach) by height above the water and slope, with kilometre-scale mottling so a 30 km plain isn't one
# paint; the baked sky visibility (vertex red) is the ambient occlusion and darkens hollows; vertex green weights an
# optional land-cover tint (Tint, none baked yet).
FAR_LAND_CODE = """
float3 n = normalize(N);
float slope = 1.0 - n.z;
float h = (P.z - WaterZ) * 0.01;
float2 q = P.xy * 1e-5;
float m = 0.5 + 0.5 * sin(q.x * 3.1 + sin(q.y * 2.3) * 1.7) * sin(q.y * 2.7 + sin(q.x * 1.9) * 1.3);
float f = 0.5 + 0.5 * sin(q.x * 17.0 + sin(q.y * 13.0)) * sin(q.y * 19.0 - q.x * 7.0);
float3 grass = float3(0.36, 0.36, 0.16);
float3 woods = float3(0.16, 0.22, 0.08);
float3 flats = float3(0.24, 0.28, 0.12);
float3 rock = float3(0.40, 0.33, 0.27);
float3 sand = float3(0.50, 0.42, 0.30);
if (Land > 0.5)
{
    // marseille-look: the garrigue's (BuildChunk's palette), its bare limestone mottled in at the kilometre scale.
    grass = lerp(float3(0.22, 0.23, 0.14), float3(0.50, 0.48, 0.42), saturate(f * 1.4 - 0.45));
    woods = float3(0.12, 0.16, 0.08);
    flats = grass;
    rock = float3(0.62, 0.60, 0.54);
    sand = float3(0.50, 0.48, 0.43);
}
float3 col = lerp(grass, woods, saturate(m * 0.8 + 0.3 * f - 0.1));
col = lerp(flats, col, smoothstep(0.3, 0.9, h));
col = lerp(sand, col, smoothstep(0.05, 0.4, h));
col = lerp(col, rock, smoothstep(0.12, 0.45, slope));
col = lerp(col, Tint.rgb, VC.g * Tint.a);
col *= 0.9 + 0.2 * f;
AO = lerp(0.35, 1.0, VC.r);
return col * lerp(0.75, 1.0, VC.r);
"""


def build_far_land():
    """M_FarLand: the far coast ring's land (Nanite, opaque, no shadow: the components opt out of shadows, Lumen and the
    distance fields). InnerCm and BandCm are set per world by ALakeTerrainActor (a dynamic instance)."""
    mat = world_material("M_FarLand")
    mat.set_editor_property("used_with_static_lighting", False)
    mat.set_editor_property("used_with_instanced_static_meshes", False)
    # The curvature at 60 km (242 m) plus the burial of the highest land a tile can reach inside the hand-over.
    mat.set_editor_property("max_world_position_offset_displacement", 100000.0)
    F1 = unreal.CustomMaterialOutputType.CMOT_FLOAT1
    F3 = unreal.CustomMaterialOutputType.CMOT_FLOAT3
    vc = node(mat, unreal.MaterialExpressionVertexColor, -900, 0)
    # The height above the water before the curvature drop (with it, land 15 km off reads 30 m under the water).
    pos = node(mat, unreal.MaterialExpressionWorldPosition, -900, 150,
               world_position_shader_offset=unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
    nrm = node(mat, unreal.MaterialExpressionVertexNormalWS, -900, 250)
    tint = vector(mat, "Tint", (0.30, 0.30, 0.18, 0.0), -900, 350)
    wz = node(mat, unreal.MaterialExpressionCollectionParameter, -900, 450)
    wz.set_editor_property("collection", world_collection())
    wz.set_editor_property("parameter_name", "WaterZ")
    c = custom(mat, FAR_LAND_CODE, ["VC", "P", "N", "Tint", "WaterZ", "Land"], F3, -500, 100, extra_outputs=[("AO", F1)])
    land = node(mat, unreal.MaterialExpressionCollectionParameter, -900, 550)
    land.set_editor_property("collection", world_collection())
    land.set_editor_property("parameter_name", "Land")
    connect(land, "", c, "Land")
    connect(vc, "", c, "VC")
    connect(pos, "", c, "P")
    connect(nrm, "", c, "N")
    connect(tint, "RGBA", c, "Tint")
    connect(wz, "", c, "WaterZ")
    MEL.connect_material_property(c, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(c, "AO", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    MEL.connect_material_property(node(mat, unreal.MaterialExpressionConstant, -300, 300, r=0.92), "", unreal.MaterialProperty.MP_ROUGHNESS)
    w = custom(mat, FAR_LAND_WPO, ["WP", "Cam", "InnerCm", "BandCm"], F3, -500, 600)
    connect(node(mat, unreal.MaterialExpressionWorldPosition, -900, 600), "", w, "WP")
    connect(node(mat, unreal.MaterialExpressionCameraPositionWS, -900, 680), "", w, "Cam")
    connect(scalar(mat, "InnerCm", 800000.0, -900, 760), "", w, "InnerCm")
    connect(scalar(mat, "BandCm", 981000.0, -900, 840), "", w, "BandCm")
    MEL.connect_material_property(w, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)


def build_vehicle_paint():
    """The bridge traffic's paint: colour per instance (custom data 0..2, set by ABridgesActor), glossy clear-coated."""
    mat = world_material("M_VehiclePaint")
    chans = [node(mat, unreal.MaterialExpressionPerInstanceCustomData, -900, i * 120, data_index=i, const_default_value=0.5) for i in range(3)]
    rg = node(mat, unreal.MaterialExpressionAppendVector, -650, 60)
    connect(chans[0], "", rg, "A")
    connect(chans[1], "", rg, "B")
    rgb = node(mat, unreal.MaterialExpressionAppendVector, -450, 120)
    connect(rg, "", rgb, "A")
    connect(chans[2], "", rgb, "B")
    MEL.connect_material_property(rgb, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(scalar(mat, "Roughness", 0.28, -450, 300), "", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.connect_material_property(scalar(mat, "Metallic", 0.35, -450, 400), "", unreal.MaterialProperty.MP_METALLIC)
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    # Containers on the ship: the same per-instance colour, matte weathered paint.
    path = f"{WORLD_FOLDER}/MI_World_ContainerPaint"
    mi = unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else \
        ASSETS.create_asset("MI_World_ContainerPaint", WORLD_FOLDER, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, mat)
    MEL.set_material_instance_scalar_parameter_value(mi, "Roughness", 0.7)
    MEL.set_material_instance_scalar_parameter_value(mi, "Metallic", 0.0)   # paint, not metal (docs/ship-backlit)
    MEL.update_material_instance(mi)
    unreal.EditorAssetLibrary.save_loaded_asset(mi)


NAVAID_CODE = """
// Visual V6: an aid's paint (colour per instance) weathered the way steel buoys and treated piles are: rust weeping in
// streaks down from seams and fittings, sun-faded chalky paint on top, and a band of green-brown growth from the waterline
// up (with slime below it). LP: local position (cm, origin at the waterline or the pile's foot); UV.x runs round the part.
float z = LP.z / 100.0;
float3 c = Col;
float r = 0.55;
float lane = floor(UV.x * 5.0);
float h = frac(sin(lane * 91.7 + 3.1) * 4375.5);
float run = saturate(1.0 - frac(z * 0.6 + h)) * step(0.55, h) * saturate(z * 2.0);
c = lerp(c, float3(0.28, 0.13, 0.05), run * 0.55);
c = lerp(c, c * 1.15 + 0.04, saturate((z - 1.0) * 0.3));
float edge = 0.14 + 0.03 * sin(UV.x * 9.0 + h * 6.0);
float growth = 1.0 - smoothstep(edge - 0.04, edge, z);
c = lerp(c, float3(0.07, 0.09, 0.04), growth * 0.85);
r = lerp(r, 0.35, growth);
Out = r;
return c;
"""


def build_navaid_paint():
    mat = world_material("M_NavaidPaint")
    chans = [node(mat, unreal.MaterialExpressionPerInstanceCustomData, -1100, i * 120, data_index=i, const_default_value=0.5) for i in range(3)]
    rg = node(mat, unreal.MaterialExpressionAppendVector, -850, 60)
    connect(chans[0], "", rg, "A")
    connect(chans[1], "", rg, "B")
    rgb = node(mat, unreal.MaterialExpressionAppendVector, -650, 120)
    connect(rg, "", rgb, "A")
    connect(chans[2], "", rgb, "B")
    lp = node(mat, unreal.MaterialExpressionLocalPosition, -650, 300)
    uv = node(mat, unreal.MaterialExpressionTextureCoordinate, -650, 400)
    F1 = unreal.CustomMaterialOutputType.CMOT_FLOAT1
    c = custom(mat, NAVAID_CODE, ["Col", "LP", "UV"], unreal.CustomMaterialOutputType.CMOT_FLOAT3, -400, 200, extra_outputs=[("Out", F1)])
    connect(rgb, "", c, "Col")
    connect(lp, "", c, "LP")
    connect(uv, "", c, "UV")
    MEL.connect_material_property(c, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(c, "Out", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)


HOUSE_WALL_CODE = """
// Visual V6: the walls of the OSM buildings (Tools/blender/build_houses.py archetypes scaled to each footprint). Per instance:
// D0 wall colour, D1 (pattern 0 brick, 1 lap siding, 2 stucco; height m; seed). Windows are laid out in world space so
// they keep their size: storeys of 2.9 m, a window every 3.2 m along the wall, some lit at night. The face normal comes from
// the position's screen derivatives (the vertex-normal input is not in world space on these Nanite instances); the
// ray-tracing hit and compute shaders have none, so they take the vertex normal.
#if RAYHITGROUPSHADER || COMPUTESHADER
float3 n = normalize(N);
#else
float3 n = normalize(cross(ddy(WP), ddx(WP)));
#endif
float2 t = normalize(float2(-n.y, n.x) + 1e-4);
float u = dot(WP.xy, t) / 100.0;
float3 c = D0;
float pat = D1.x, height = D1.y, seed = D1.z;
// Graphics G2: pattern + 10 = a near house with modelled windows (Tools/blender/build_houses_near.py): no painted ones.
float modelled = step(9.5, pat);
pat -= 10.0 * modelled;
// G: the instance's ground height (m, custom data 9).
float v = WP.z / 100.0 - G;
float r = 0.8;
if (pat < 0.5)
{
    float row = floor(v / 0.075);
    float bu = frac(u / 0.22 + 0.5 * fmod(row, 2.0));
    float mortar = max(step(0.88, frac(v / 0.075)), step(0.95, bu));
    float b = frac(sin(row * 17.1 + floor(u / 0.22 + 0.5 * fmod(row, 2.0)) * 31.7) * 4375.5);
    c *= (0.85 + 0.25 * b);
    c = lerp(c, float3(0.55, 0.53, 0.5), mortar * 0.8);
}
else if (pat < 1.5)
{
    c *= 0.88 + 0.14 * frac(v / 0.17);
    r = 0.6;
}
else
{
    c *= 0.94 + 0.08 * frac(sin(dot(floor(float2(u, v) * 3.0), float2(12.9, 78.2))) * 43758.5);
}
float wu = frac(u / 3.2 + seed);
float wv = frac(v / 2.9);
float win = step(0.25, wu) * step(wu, 0.6) * step(0.3, wv) * step(wv, 0.76) * step(floor(v / 2.9) * 2.9 + 2.3, height * 0.62) * step(0.4, v) * step(abs(n.z), 0.5);
win *= 1.0 - modelled;
float3 glass = float3(0.03, 0.035, 0.04);
c = lerp(c, glass, win);
r = lerp(r, 0.05, win);
float lit = step(0.55, frac(sin(floor(u / 3.2 + seed) * 37.7 + floor(v / 2.9) * 11.3 + seed * 91.0) * 4375.5));
Emit = float3(1.0, 0.7, 0.4) * 5.0 * win * lit * Night;
Out = r;
return c;
"""

HOUSE_ROOF_CODE = """
// Asphalt shingles in world space: courses every 14 cm up the roof, tabs 33 cm along, each tab its own shade.
// The face's normal from position derivatives (VertexNormalWS isn't world space on Nanite instances), except in the
// ray-tracing hit shaders and compute shaders (Lumen's card capture), which have no derivatives: without this guard the
// cooked game has no roof shader.
#if RAYHITGROUPSHADER || COMPUTESHADER
float3 n = normalize(N);
#else
float3 n = normalize(cross(ddy(WP), ddx(WP)));
#endif
float2 t = normalize(float2(-n.y, n.x) + 1e-4);
float u = dot(WP.xy, t) / 100.0;
float v = WP.z / 100.0 / max(0.25, 1.0 - abs(n.z)) * 0.6;
float row = floor(v / 0.14);
float tab = floor(u / 0.33 + 0.5 * fmod(row, 2.0));
float b = frac(sin(row * 31.1 + tab * 17.3) * 4375.5);
float3 c = D0 * (0.8 + 0.3 * b) * (1.0 - 0.3 * step(0.9, frac(v / 0.14)));  // D0: the roof colour (custom data 6-8)
return c;
"""


def build_house_materials():
    for name, code, chans in (("M_HouseWall", HOUSE_WALL_CODE, ((0, 1, 2), (3, 4, 5))), ("M_HouseRoof", HOUSE_ROOF_CODE, ((6, 7, 8),))):
        mat = world_material(name)
        ins = ["WP", "OP", "N"]
        c = custom(mat, code, ins + [f"D{k}" for k in range(len(chans))] + (["Night", "G"] if name == "M_HouseWall" else []),
                   unreal.CustomMaterialOutputType.CMOT_FLOAT3, -300, 100,
                   extra_outputs=[("Out", unreal.CustomMaterialOutputType.CMOT_FLOAT1), ("Emit", unreal.CustomMaterialOutputType.CMOT_FLOAT3)]
                   if name == "M_HouseWall" else [])
        connect(node(mat, unreal.MaterialExpressionWorldPosition, -900, 0), "", c, "WP")
        connect(node(mat, unreal.MaterialExpressionObjectPositionWS, -900, 80), "", c, "OP")
        connect(node(mat, unreal.MaterialExpressionVertexNormalWS, -900, 160), "", c, "N")
        for k, idx in enumerate(chans):
            d = [node(mat, unreal.MaterialExpressionPerInstanceCustomData, -1300, 260 + k * 300 + j * 90, data_index=i, const_default_value=0.5) for j, i in enumerate(idx)]
            ab = node(mat, unreal.MaterialExpressionAppendVector, -1100, 300 + k * 300)
            connect(d[0], "", ab, "A")
            connect(d[1], "", ab, "B")
            abc = node(mat, unreal.MaterialExpressionAppendVector, -950, 320 + k * 300)
            connect(ab, "", abc, "A")
            connect(d[2], "", abc, "B")
            connect(abc, "", c, f"D{k}")
        MEL.connect_material_property(c, "", unreal.MaterialProperty.MP_BASE_COLOR)
        if name == "M_HouseWall":
            night = node(mat, unreal.MaterialExpressionCollectionParameter, -900, 900)
            night.set_editor_property("collection", world_collection())
            night.set_editor_property("parameter_name", "Night")
            connect(night, "", c, "Night")
            connect(node(mat, unreal.MaterialExpressionPerInstanceCustomData, -900, 1000, data_index=9, const_default_value=0.0), "", c, "G")
            MEL.connect_material_property(c, "Out", unreal.MaterialProperty.MP_ROUGHNESS)
            MEL.connect_material_property(c, "Emit", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
        else:
            MEL.connect_material_property(scalar(mat, "Roughness", 0.85, -300, 300), "", unreal.MaterialProperty.MP_ROUGHNESS)
        MEL.recompile_material(mat)
        unreal.EditorAssetLibrary.save_loaded_asset(mat)


# ---------------------------------------------------------------- houses from the G2 footprints (Graphics G6)
# WorldKit's HouseWall and HouseRoof looks (HouseKit.cpp): the colour per vertex (sRGB bytes, undecoded by the vertex
# factory), the finish in its alpha, UV0 in metres (along the wall, height above the ground), UV1 the eave height and a
# seed (+2: windows painted, for the reduced-detail band and commercial blocks).
HOUSE_KIT_WALL_CODE = """
float3 c = pow(saturate(VC.rgb), 2.2);
float code = floor(VA * 255.0 + 0.5);
float u = UV.x, v = UV.y;
float eave = Tag.x, seed = frac(Tag.y), painted = step(1.5, Tag.y);
float r = 0.8;
float3 e = float3(0.0, 0.0, 0.0);
if (code < 0.5)
{
    // Brick: 7.5 cm courses, 22 cm bricks in running bond, each its own shade; grey mortar.
    float row = floor(v / 0.075);
    float bu = frac(u / 0.22 + 0.5 * fmod(row, 2.0));
    float mortar = max(step(0.88, frac(v / 0.075)), step(0.95, bu));
    float b = frac(sin(row * 17.1 + floor(u / 0.22 + 0.5 * fmod(row, 2.0)) * 31.7) * 4375.5);
    c *= 0.85 + 0.25 * b;
    c = lerp(c, float3(0.55, 0.53, 0.5), mortar * 0.8);
    r = 0.85;
}
else if (code < 1.5)
{
    // Lap siding: 17 cm boards, each lip throwing a thin shadow line.
    float f = frac(v / 0.17);
    c *= (0.9 + 0.08 * f) * lerp(0.62, 1.0, smoothstep(0.0, 0.06, f));
    r = 0.6;
}
else if (code < 2.5)
{
    // Stucco: a fine trowelled mottle.
    float2 g = floor(float2(u, v) * 3.0);
    c *= 0.93 + 0.09 * frac(sin(dot(g, float2(12.9, 78.2))) * 43758.5);
    r = 0.9;
}
else if (code < 3.5)
{
    // Window glass: dark, glossy; some lit at night (warm), by window.
    c = float3(0.018, 0.02, 0.024);
    r = 0.04;
    // Graphics G8 (round 8: "buildings ... not detailed"): white vinyl frames and muntins (sashes 0.9 m wide, a meeting
    // rail at 0.75 m), blinds half drawn in some, and the sky's brighter reflection in the upper panes.
    float fu = frac(u / 0.9), fv2 = frac(v / 1.5);
    float frame = max(1.0 - smoothstep(0.03, 0.05, min(fu, 1.0 - fu)), 1.0 - smoothstep(0.03, 0.05, min(fv2, 1.0 - fv2)));
    frame = max(frame, 1.0 - smoothstep(0.015, 0.03, abs(fv2 - 0.5)));
    float blind = step(0.5, frac(sin(floor(u / 0.9) * 13.7 + floor(v / 1.5) * 7.9 + WP.x * 0.0001) * 4375.5)) * step(1.0 - 0.6 * frac(sin(floor(u / 0.9) * 3.1) * 437.5), fv2);
    c = lerp(c, float3(0.42, 0.40, 0.36), blind * 0.6);
    c += float3(0.03, 0.04, 0.05) * smoothstep(0.3, 1.0, fv2);
    c = lerp(c, float3(0.80, 0.80, 0.77), frame);
    r = lerp(r, 0.5, frame);
    float lit = step(0.55, frac(sin(dot(floor(WP.xy / 150.0), float2(37.7, 11.3)) + floor(WP.z / 290.0) * 7.1) * 4375.5));
    e = float3(1.0, 0.7, 0.4) * 1.5 * lit * smoothstep(0.4, 0.95, Night);   // G6: lights on at dusk, not in a storm's gloom
}
else if (code < 4.5)
{
    // A front door: raised panels.
    float2 q = float2(frac(u / 0.48), frac(v / 0.7));
    float inset = step(0.15, q.x) * step(q.x, 0.85) * step(0.12, q.y) * step(q.y, 0.88);
    c *= lerp(1.0, 0.82, inset);
    r = 0.45;
}
else if (code<5.5)
{
    // A sectional garage door: four horizontal panels with grooves.
    float f = frac(v / 0.53);
    c *= lerp(0.7, 1.0, smoothstep(0.0, 0.04, f) * smoothstep(1.0, 0.94, f)) * (0.96 + 0.04 * step(0.5, frac(u / 0.6)));
    r = 0.5;
}
else if (code<6.5)
{
    // Painted timber and canvas, reserved for the optional clubhouse kit.
    r=0.56;
}
else if (code<7.5)
{
    // Pool floor with blue-green depth tint and crossing caustics.
    float2 q=WP.xy*0.01;
    float ripple=sin(q.x*9.4+sin(q.y*4.7))+sin(q.y*12.8+sin(q.x*8.3));
    float caustic=pow(saturate(1.0-abs(ripple)*0.83),5.0);
    c=float3(0.028,0.31,0.38)*(0.92+0.08*ripple+0.21*caustic);
    r=0.075+0.028*ripple;
}
else if (code<8.5)
{
    // A darker lower pane, sky above, occasional partially lowered shades.
    // The actual mullions, head trim and sill stand clear of this glass.
    float sky=smoothstep(0.18,1.38,v);
    float shade=step(0.54,seed)*smoothstep(0.36+0.64*seed,0.40+0.64*seed,v);
    float slat=0.78+0.18*smoothstep(0.06,0.7,frac(v*24.));
    c=lerp(float3(0.018,0.04,0.045),float3(0.12,0.21,0.26),sky)*(0.7+0.55*seed);
    c=lerp(c,float3(0.41,0.35,0.26)*slat,0.68*shade);
    c*=0.62+0.38*smoothstep(0.,0.065,min(u,1.19-u));
    r=0.095+0.09*shade;
    e=float3(1.,0.68,0.38)*smoothstep(0.42,0.91,Night)*(0.38+seed);
}
else
{
    float blade=frac(v/0.063);
    float vis=1.-smoothstep(0.013,0.055,fwidth(v));
    float border=1.-smoothstep(0.012,0.037,min(u,0.34-u));
    c*=lerp(0.93,0.45+0.86*blade,vis*(1.-border));
    r=0.58;
}
// Windows painted on the plain walls far from the water (and on commercial blocks): 2.9 m storeys, one every 3.2 m.
if (painted > 0.5 && code < 2.5)
{
    float wu = frac(u / 3.2 + seed);
    float wv = frac(v / 2.9);
    float win = step(0.25, wu) * step(wu, 0.6) * step(0.3, wv) * step(wv, 0.76) * step(floor(v / 2.9) * 2.9 + 2.3, eave) * step(0.4, v);
    // Graphics G8: a white frame round each painted window, a muntin across, the sky in the top half.
    float wf = step(0.23, wu) * step(wu, 0.62) * step(0.28, wv) * step(wv, 0.78) * step(floor(v / 2.9) * 2.9 + 2.3, eave) * step(0.4, v);
    float mun = (1.0 - smoothstep(0.004, 0.008, abs(wu - 0.425))) + (1.0 - smoothstep(0.006, 0.012, abs(wv - 0.53)));
    c = lerp(c, float3(0.80, 0.80, 0.77), saturate(wf - win + saturate(mun) * win));
    c = lerp(c, float3(0.03, 0.035, 0.04) + float3(0.03, 0.04, 0.05) * smoothstep(0.53, 0.76, wv), win * (1.0 - saturate(mun)));
    r = lerp(r, 0.05, win);
    float lit = step(0.55, frac(sin(floor(u / 3.2 + seed) * 37.7 + floor(v / 2.9) * 11.3 + seed * 91.0) * 4375.5));
    e += float3(1.0, 0.7, 0.4) * 1.8 * win * lit * smoothstep(0.4, 0.95, Night);
}
// Weathering: splash-back near the ground, a little grime under the eaves.
c *= lerp(0.78, 1.0, saturate(v / 0.5)) * lerp(1.0, 0.9, saturate((v - eave + 0.6) / 0.6) * step(code, 2.5));
// Graphics G8: the soffit's shadow band and a white fascia line at the eave, and a downspout at each end of a wall run
// (every 9 m along it), on walls.
float wallish = step(code, 2.5);
c = lerp(c, c * 0.55, wallish * saturate(1.0 - abs(v - eave + 0.18) / 0.18) * step(v, eave));
float spout = (1.0 - smoothstep(0.03, 0.045, abs(frac(u / 9.0 + seed * 0.37) - 0.5) * 9.0)) * step(v, eave) * wallish;
c = lerp(c, float3(0.78, 0.78, 0.75), spout);
Emit = e;
Out = r;
return c;
"""

HOUSE_KIT_ROOF_CODE = """
float3 c = pow(saturate(VC.rgb), 2.2);
float code = floor(VA * 255.0 + 0.5);
float u = UV.x, v = UV.y;   // along the eave, up the slope (m)
float r = 0.85;
if (code < 0.5)
{
    // Asphalt shingles: 14 cm courses, 33 cm tabs, each its own shade; the course lines in shadow.
    float row = floor(v / 0.14);
    float tab = floor(u / 0.33 + 0.5 * fmod(row, 2.0));
    float b = frac(sin(row * 31.1 + tab * 17.3 + Tag.x * 91.0) * 4375.5);
    c *= (0.8 + 0.3 * b) * (1.0 - 0.3 * step(0.9, frac(v / 0.14)));
    // Streaks and weathering over the whole roof (tens of metres): no two roofs alike.
    c *= 0.9 + 0.12 * frac(sin(floor(u / 3.0) * 12.7 + Tag.x * 47.0) * 4375.5);
    // Graphics G8: granule speckle on every tab, black algae streaks (Gloeocapsa) running down from the ridge on the
    // shaded slopes, darker at the eave's drip edge, and patchy replacement shingles.
    c *= 0.9 + 0.2 * frac(sin(dot(floor(float2(u, v) * 40.0), float2(12.9, 78.2))) * 43758.5);
    float lane = frac(sin(floor(u / 0.7) * 41.3 + Tag.x * 13.0) * 4375.5);
    float algae = step(0.55, lane) * exp(-pow((frac(u / 0.7) - 0.5) * (3.0 + 4.0 * lane), 2.0)) * saturate(1.0 - v / (3.0 + 5.0 * lane) + 0.6);
    c = lerp(c, c * float3(0.45, 0.47, 0.45), algae * 0.6);
    c *= lerp(0.75, 1.0, saturate(v / 0.25));
    float patch = step(0.93, frac(sin(floor(u / 1.0) * 7.7 + floor(v / 0.7) * 19.3 + Tag.x * 3.0) * 4375.5));
    c = lerp(c, c * 1.25, patch);
}
else if (code < 1.5)
{
    // A flat roof's membrane or gravel: mottled, a seam every 3 m.
    float2 g = floor(float2(u, v) * 2.0);
    c *= (0.9 + 0.12 * frac(sin(dot(g, float2(12.9, 78.2))) * 43758.5)) * (1.0 - 0.15 * step(0.97, frac(u / 3.0)));
    r = 0.9;
}
else
{
    // Standing-seam metal: ribs every 45 cm.
    c *= 0.9 + 0.1 * step(0.92, frac(u / 0.45));
    r = 0.4;
}
Out = r;
return c;
"""


def build_house_kit_materials():
    F1, F3 = unreal.CustomMaterialOutputType.CMOT_FLOAT1, unreal.CustomMaterialOutputType.CMOT_FLOAT3
    for name, code, slot in (("M_HouseKitWall", HOUSE_KIT_WALL_CODE, "HouseWall"), ("M_HouseKitRoof", HOUSE_KIT_ROOF_CODE, "HouseRoof")):
        mat = world_material(name)
        wall = name == "M_HouseKitWall"
        ins = ["UV", "Tag", "VC", "VA"] + (["WP", "Night"] if wall else [])
        c = custom(mat, code, ins, F3, -300, 100, extra_outputs=[("Out", F1)] + ([("Emit", F3)] if wall else []))
        connect(node(mat, unreal.MaterialExpressionTextureCoordinate, -900, 0, coordinate_index=0), "", c, "UV")
        connect(node(mat, unreal.MaterialExpressionTextureCoordinate, -900, 100, coordinate_index=1), "", c, "Tag")
        vc = node(mat, unreal.MaterialExpressionVertexColor, -900, 200)
        connect(vc, "", c, "VC")
        connect(vc, "A", c, "VA")
        if wall:
            connect(node(mat, unreal.MaterialExpressionWorldPosition, -900, 300), "", c, "WP")
            night = node(mat, unreal.MaterialExpressionCollectionParameter, -900, 400)
            night.set_editor_property("collection", world_collection())
            night.set_editor_property("parameter_name", "Night")
            connect(night, "", c, "Night")
            MEL.connect_material_property(c, "Emit", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
        MEL.connect_material_property(c, "", unreal.MaterialProperty.MP_BASE_COLOR)
        MEL.connect_material_property(c, "Out", unreal.MaterialProperty.MP_ROUGHNESS)
        MEL.recompile_material(mat)
        unreal.EditorAssetLibrary.save_loaded_asset(mat)
        # The kit's look instance (WorldKit KitMaterial: MI_World_<slot>).
        path = f"{WORLD_FOLDER}/MI_World_{slot}"
        mi = unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else \
            ASSETS.create_asset(f"MI_World_{slot}", WORLD_FOLDER, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        MEL.set_material_instance_parent(mi, mat)
        MEL.update_material_instance(mi)
        unreal.EditorAssetLibrary.save_loaded_asset(mi)


# Slot -> (colour, roughness, pattern, windows, metallic). Rock: the pale Austin-chalk limestone riprap of the lake's shore.
# The rest are the generated structures' looks and must match KitLook() in Source/SailingSim/Private/WorldKit.cpp.
WORLD_LIBRARY = {
    "Rock": ((0.52, 0.49, 0.43), 0.9, 4.25, 0.0, 0.0),   # 4.25: the stone variant of concrete's pattern (near-shore phase 3)
    "Decking": ((0.42, 0.40, 0.36), 0.85, 1.0, 0.0, 0.0),
    "Floats": ((0.025, 0.025, 0.024), 0.55, 11.0, 0.0, 0.0),   # texture loop, club docks: black polyethylene (pattern 11)
    "Pilings": ((0.32, 0.27, 0.21), 0.9, 9.0, 0.0, 0.0),    # Graphics G8: wood (pattern 9), was concrete
    "Metal": ((0.75, 0.76, 0.78), 0.3, 0.0, 0.0, 1.0),
    "White": ((0.85, 0.86, 0.84), 0.45, 10.0, 0.0, 0.0),   # Graphics G8: weathered dock boxes (pattern 10)
    "Siding": ((0.78, 0.74, 0.64), 0.75, 3.0, 1.0, 0.0),
    "Roof": ((0.20, 0.20, 0.21), 0.8, 2.0, 0.0, 0.0),
    "Concrete": ((0.62, 0.60, 0.56), 0.85, 4.0, 0.0, 0.0),
    "PoolWater": ((0.10, 0.45, 0.55), 0.05, 0.0, 0.0, 0.0),
    "Trim": ((0.88, 0.88, 0.86), 0.5, 0.0, 0.0, 0.0),
    "Lamp": ((0.15, 0.15, 0.15), 0.5, 5.0, 0.0, 0.5),
    "Asphalt": ((0.11, 0.11, 0.11), 0.9, 6.0, 0.0, 0.0),
    "Steel": ((0.30, 0.36, 0.40), 0.55, 5.0, 0.0, 0.6),
    "LampGlow": ((1.0, 0.78, 0.50), 0.4, 0.0, 0.0, 0.0, 40.0),
    "Riprap": ((0.50, 0.47, 0.42), 0.9, 7.0, 0.0, 0.0),
    # Shore plants (Graphics G2, Tools/blender/build_reeds.py): cattail and rush blades, cattail heads.
    "Reed": ((0.17, 0.21, 0.08), 0.75, 2.0, 0.0, 0.0),
    "ReedHead": ((0.20, 0.12, 0.06), 0.85, 0.0, 0.0, 0.0),
    # Near houses (Graphics G2): front doors.
    "Door": ((0.30, 0.10, 0.06), 0.45, 0.0, 0.0, 0.0),
    # Landmarks (Tools/blender/build_landmarks.py slots).
    "PlatformPaint": ((0.62, 0.45, 0.03), 0.6, 5.0, 0.0, 0.2),
    "AviationRed": ((0.55, 0.06, 0.02), 0.5, 0.0, 0.0, 0.0),
    # Club docks pass 2 (Tools/blender/build_docks.py): the fire extinguisher cabinets' powder-coated red.
    "SafetyRed": ((0.62, 0.04, 0.03), 0.45, 0.0, 0.0, 0.0),
    "Brick":((0.36, 0.15, 0.09), 0.85, 4.0, 0.0, 0.0),
    # Marseille's landmarks (harbour kit): pale Cassis-type limestone, the basilica's green Golfolina stone courses, Roman
    # tile, gilded copper.
    "Limestone": ((0.64, 0.60, 0.52), 0.85, 4.0, 0.0, 0.0),
    "StoneGreen": ((0.28, 0.31, 0.25), 0.8, 4.0, 0.0, 0.0),
    "RoofTile": ((0.40, 0.17, 0.09), 0.8, 2.0, 0.0, 0.0),
    "Gold": ((0.80, 0.58, 0.22), 0.3, 0.0, 0.0, 1.0),
    # Vehicles (Tools/blender/build_props.py slots).
    "Glass": ((0.03, 0.035, 0.04), 0.06, 0.0, 0.0, 0.0),
    "Tyre": ((0.03, 0.03, 0.03), 0.85, 0.0, 0.0, 0.0),
    "HeadLight": ((0.9, 0.9, 0.85), 0.2, 0.0, 0.0, 0.0, 60.0),
    "TailLight": ((0.6, 0.03, 0.02), 0.3, 0.0, 0.0, 0.0, 30.0),
    "Trailer": ((0.80, 0.80, 0.78), 0.5, 5.0, 0.0, 0.3),
    # Navaids (Tools/blender/build_navaids.py slots): retroreflective tape.
    "Reflective": ((0.85, 0.85, 0.82), 0.3, 0.0, 0.0, 0.0),
    # Vessels (Tools/blender/build_vessels.py slots).
    "Gelcoat": ((0.80, 0.80, 0.78), 0.3, 0.0, 0.0, 0.0),
    "Antifouling": ((0.33, 0.04, 0.03), 0.8, 0.0, 0.0, 0.0),
    "TrimGreen": ((0.03, 0.14, 0.08), 0.45, 0.0, 0.0, 0.0),
    "Deck": ((0.55, 0.55, 0.52), 0.8, 0.0, 0.0, 0.0),
    "Cushion": ((0.62, 0.56, 0.44), 0.7, 0.0, 0.0, 0.0),
    "Net": ((0.05, 0.06, 0.05), 0.95, 0.0, 0.0, 0.0),
    "Barge": ((0.22, 0.10, 0.05), 0.85, 5.0, 0.0, 0.0),   # painted steel is a dielectric (docs/ship-backlit; pc/far-shore)
    "Cargo": ((0.40, 0.36, 0.30), 0.95, 4.0, 0.0, 0.0),
    "Pilothouse": ((0.80, 0.80, 0.78), 0.4, 3.0, 1.0, 0.0),
    "Funnel": ((0.08, 0.08, 0.09), 0.6, 0.0, 0.0, 0.0),
    # Graphics G6: pattern 8, rust weeping from the deck edge. Ship backlit (docs/ship-backlit): painted steel is a
    # dielectric (metallic 0, which had cut the sky's diffuse on the shaded side by a fifth) and a weathered navy, not
    # near-black (0.03 to 0.12 linear, LRV 6, read as a hole against a bright sky): sun-faded navy, LRV about 10.
    "ShipHull": ((0.07, 0.10, 0.17), 0.55, 8.0, 0.0, 0.0),
    "Lifeboat": ((0.75, 0.22, 0.02), 0.45, 0.0, 0.0, 0.0),      # SOLAS orange
}


# MATERIALS_ONLY=build_sky_dome,build_terrain rebuilds just those (the rest stay as they are, unsaved and untouched).
ONLY = [n for n in os.environ.get("MATERIALS_ONLY", "").split(",") if n]


def builder_hashes():
    """Each build_* passed to build(): a hash of its code and of every top-level function and constant it reaches (line
    numbers and comments don't count), so a change anywhere a material comes from changes its hash."""
    import ast
    import hashlib
    with open(os.path.abspath(__file__), encoding="utf-8") as f:
        tree = ast.parse(f.read())
    nodes, uses = {}, {}
    for node in tree.body:
        names = [node.name] if isinstance(node, (ast.FunctionDef, ast.ClassDef)) else \
            [t.id for t in getattr(node, "targets", [getattr(node, "target", None)]) if isinstance(t, ast.Name)]
        for n in names:
            nodes[n] = ast.dump(node, include_attributes=False)
            uses[n] = {x.id for x in ast.walk(node) if isinstance(x, ast.Name)}
    builders = [c.args[0].id for c in ast.walk(tree) if isinstance(c, ast.Call) and getattr(c.func, "id", "") == "build"
                and c.args and isinstance(c.args[0], ast.Name)]
    out = {}
    for b in builders:
        seen, todo = set(), [b]
        while todo:
            n = todo.pop()
            if n in seen or n not in nodes:
                continue
            seen.add(n)
            todo.extend(uses[n])
        text = "".join(nodes[n] for n in sorted(seen))
        # Text a builder takes from another file (the shore wash HLSL shared with M_Ground and M_ShoreEdge) counts too.
        if any("shore_wash" in uses[n] for n in seen):
            with open(shore_wash.__file__, encoding="utf-8") as f:
                text += f.read()
        if any("W" in uses[n] for n in seen):   # the wet world's HLSL (Tools/envloop/wet-world/wet_world.py)
            with open(W.__file__, encoding="utf-8") as f:
                text += f.read()
        if "BOAT_CODE" in seen:
            text += WATER_RETURN + PANE_FINISH
        out[b] = hashlib.sha1(text.encode()).hexdigest()
    return out


# MATERIALS_AUTO=1 (scripts/windows/run-python.ps1 sets it; FULL=1 there turns it off): only the builders whose hash
# differs from the last run's (Saved/MaterialsBuilt.json, per checkout), so one material change rebuilds one material.
# Everything is rebuilt when there's no stamp yet (a fresh clone) or when the assets this script writes changed since
# its last run some other way (a git checkout, merge or reset of Content: their names, sizes and times are stamped).
# Inputs outside this file (the fabric scans, the cloud noise) aren't hashed: run with FULL=1 after changing them.
REPO_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
STAMP = os.path.join(REPO_DIR, "Saved", "MaterialsBuilt.json")
OUTPUT_DIRS = ("Materials", "Boats", "Boats/Materials", "World", "Crew/Fabric")   # where the builders save (top level)


def outputs_digest():
    import hashlib
    h = hashlib.sha1()
    for d in OUTPUT_DIRS:
        folder = os.path.join(REPO_DIR, "Content", d)
        for name in sorted(os.listdir(folder)) if os.path.isdir(folder) else []:
            if name.endswith(".uasset"):
                st = os.stat(os.path.join(folder, name))
                h.update(f"{d}/{name} {st.st_size} {st.st_mtime_ns}\n".encode())
    return h.hexdigest()


HASHES = builder_hashes()   # every run stamps what it built (a full run too), so the next auto run starts from it
if os.environ.get("MATERIALS_AUTO") == "1" and not ONLY and os.path.exists(STAMP):
    import json
    with open(STAMP) as f:
        _last = json.load(f)
    if _last.get("_outputs") != outputs_digest():
        unreal.log("Materials: the assets changed outside this script since its last run: rebuilding all")
    else:
        ONLY = [b for b, h in HASHES.items() if _last.get(b) != h] or ["(none)"]
        unreal.log(f"Materials: changed since the last build: {', '.join(ONLY)}")
BUILT = []


def build(fn):
    if not ONLY or fn.__name__ in ONLY:
        fn()
        BUILT.append(fn.__name__)


def write_stamp():
    """Records the hashes of what this run built (and keeps the rest) and the assets as it leaves them."""
    import json
    last = {}
    if os.path.exists(STAMP):
        with open(STAMP) as f:
            last = json.load(f)
    last.update({b: HASHES[b] for b in BUILT if b in HASHES})
    last["_outputs"] = outputs_digest()
    os.makedirs(os.path.dirname(STAMP), exist_ok=True)
    with open(STAMP, "w") as f:
        json.dump(last, f, indent=1, sort_keys=True)


build(build_water)
build(build_water_v4)
build(build_spray)
build(build_spray_gpu)
build(build_far_cap)
build(build_bow_wave)
build(build_cloud_layers)
build(build_cloud_cache)
build(build_sky_env_probe)
build(build_sky_dome)
build(build_lens_water)
build(build_trees_materials)
build(build_grove_crown)
build(build_world_surface)
build(build_marina_surfaces)
build(build_far_land)
build(build_vehicle_paint)
build(build_navaid_paint)
build(build_house_materials)
build(build_house_kit_materials)
build(build_terrain)
build(build_far_weed)
build(build_shore_plants)
build(build_blown_leaves)
build(build_rain)
build(build_rain_late)
build(build_rain_drops)
build(build_rain_drops_late)
build(build_rain_continuous)
build(build_rain_curtain)
build(build_rain_wall)
build(build_waterspout)
build(build_scud)   # docs/sky-churn/
build(build_smoke)
build(build_emissive)
build(build_sail)
build(build_ghost)
build(build_lens_distortion)

# ---------------------------------------------------------------- crew cloth (Graphics G3)
FABRIC_FOLDER = "/Game/Crew/Fabric"
FABRIC_RAW = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "Data", "Fabrics", "raw")
# CC0 scans from ambientCG (Data/Fabrics/raw, fetched by Tools/fabrics/fetch_fabrics.sh): the knit or weave's relief and
# roughness; the colour is the sailor's, modulated by the scan's own light and dark (its mean luminance, measured in the
# venv, normalises it to 1). Fabric070: sportswear knit (the polo's pique); Fabric048: polyester vest (the life jacket's
# shell); Fabric036: smooth woven cotton (cap).
FABRIC_SETS = {"Fabric070": 0.4114, "Fabric048": 0.9051, "Fabric036": 0.4931, "Leather038": 0.2911}
FABRIC_CODE = r"""
// Graphics G3 crew cloth: the sailor's colour over the scan's knit (its luminance, normalised by its mean), a slow dye
// variation, the scan's normal faded with distance (past a few metres the knit is under a pixel and only shimmers), and
// fuzz: cotton and polyester scatter light at grazing angles (the sheen on a shoulder against the sun).
float lumA = dot(A, float3(0.3, 0.59, 0.11));
float detail = lerp(1.0, lumA / max(AvgLum, 0.05), DetailAmount);
float dye = 1.0 + 0.05 * sin(WP.x * 0.031 + WP.z * 0.017) * sin(WP.y * 0.027 - WP.z * 0.011);
AlbedoOut = saturate(C.rgb * detail * dye);
float fade = saturate(1.0 - (Depth - 150.0) / 600.0);
float3 tn = normalize(lerp(float3(0, 0, 1), Nt, saturate(Strength * fade)));
// Graphics G8: a life jacket's foam is sewn into vertical channels (ChanPeriod along U, in metres; 0 off): each panel a
// low pillow (4 mm), the seams between them darker. Round 11 (the channels all round read as a pool toy): the two front
// panels are flat foam, so the channels run only on the back and sides, where |U| (0 at the front's centre, build_vest.py)
// is past ChanFront.
if (ChanPeriod > 0.0)
{
    float cmask = saturate((abs(UV0.x) - ChanFront) / 0.02);
    float f = frac(UV0.x / ChanPeriod) - 0.5;
    float slope = -0.004 * 3.14159 * sin(3.14159 * f) / ChanPeriod;
    float cfade = saturate(1.0 - (Depth - 600.0) / 1200.0) * cmask;
    tn = normalize(float3(tn.xy + float2(-slope * 2.5 * cfade, 0.0), tn.z));
    AlbedoOut *= 1.0 - 0.22 * cmask * pow(saturate(abs(2.0 * f)), 10.0);
}
RoughOut = saturate(lerp(RoughBase, R, 0.6 * fade + 0.2));
FuzzOut = Sheen;
// FABRIC_WEAR >>> (texture loop, crew fabric: docs/texloop-crewfabric; Tools/texloop/crewfabric/port.py mirrors these
// lines). The crew's gear wears with Age and Care (the pawn sets them from -SailingCrewAge or -SailingBoatAge) through the
// loop's Time/Dirt split. Kind picks the cloth (0 none: webbing, leather; 1 coated nylon shell, the life jackets; 2 knit,
// the polo; 3 cotton twill cap; 4 cotton twill shorts). Everything is laid out in the garment's own UVs (UVm metres a UV
// unit), so it rides with the sailor. Age unset (-1): exactly as before.
float fwOn = step(0.0, Age) * step(0.5, Kind);
float fwAge = max(Age, 0.0);
float fwTime = fwOn * saturate(0.25 * (1.0 - exp(-fwAge / 0.75)) + 0.75 * (1.0 - exp(-fwAge / 18.0)));
float fwDirt = fwOn * saturate((1.0 - exp(-fwAge)) * (0.15 + 0.85 * (1.0 - saturate(Care))));
int fk = (int)(Kind + 0.5);
// Per cloth: (sun fade, grime, mildew, pilling) and (sweat and salt tide marks, coating loss).
float4 fwW = fk == 1 ? float4(0.50, 1.00, 1.00, 0.00) : fk == 2 ? float4(0.40, 0.75, 0.00, 1.00) : fk == 3 ? float4(0.75, 0.85, 0.60, 0.25) : float4(0.50, 0.80, 0.30, 0.35);
float2 fwW2 = fk == 1 ? float2(0.00, 1.00) : fk == 2 ? float2(0.00, 0.00) : fk == 3 ? float2(1.00, 0.00) : float2(0.00, 0.00);
float2 fwP = UV0 * UVm * 100.0;     // cm along the garment
// one octave of value noise on a unit grid, rounded (no square cells)
#define FW_VN(q_, out_) { float2 fq_ = (q_), fi_ = floor(fq_), ff_ = frac(fq_); ff_ = ff_ * ff_ * (3.0 - 2.0 * ff_); \
    out_ = lerp(lerp(frac(sin(dot(fi_, float2(27.1, 61.7))) * 4375.5), frac(sin(dot(fi_ + float2(1, 0), float2(27.1, 61.7))) * 4375.5), ff_.x), \
                lerp(frac(sin(dot(fi_ + float2(0, 1), float2(27.1, 61.7))) * 4375.5), frac(sin(dot(fi_ + float2(1, 1), float2(27.1, 61.7))) * 4375.5), ff_.x), ff_.y); }
float fwA, fwB, fwC, fwD;
FW_VN(fwP / 9.0, fwA);                                               // 9 cm: where the sun and the folds left it lighter
FW_VN(float2(fwP.x * 0.8 - fwP.y * 0.6, fwP.x * 0.6 + fwP.y * 0.8) / 3.1 + 5.3, fwB);
float fwBlot = 0.65 * fwA + 0.35 * fwB;
FW_VN(fwP / 14.0 + 11.7, fwC);                                       // 14 cm: grime where hands, laps and the deck rub
FW_VN(float2(fwP.x * 0.6 - fwP.y * 0.8, fwP.x * 0.8 + fwP.y * 0.6) / 4.3 + 2.9, fwD);
float fwGrimeN = 0.65 * fwC + 0.35 * fwD;
float fwSky = saturate(0.5 + 0.5 * Nw.z);                           // UV dose: shoulders and the cap's crown, little underneath
float fwNear = 1.0 - smoothstep(60.0, 150.0, Depth);     // millimetre detail: within arm's reach only
// Sun fade: the dye loses chroma and lifts toward a warm pale grey (royal blue to powder blue, red to salmon, yellow to
// cream); most on the faces that see the sky, patchy with the folds, and on the knit's raised loops.
float fwLum = dot(AlbedoOut, float3(0.3, 0.59, 0.11));
float3 fwFaded = lerp(AlbedoOut, float3(fwLum, fwLum, fwLum), 0.55) + 0.07 * (1.0 - fwLum) * float3(1.0, 0.98, 0.94);
float fwFade = saturate(pow(fwTime, 0.7) * fwW.x * (0.35 + 0.65 * fwSky) * (0.8 + 0.4 * fwBlot) * lerp(1.0, saturate(detail), 0.3));
AlbedoOut = lerp(AlbedoOut, fwFaded, fwFade);
// The nylon's polyurethane coat wears off: matt, and a little fuzzier at grazing angles.
RoughOut = lerp(RoughOut, 0.88, 0.6 * fwTime * fwW2.y);
// Grime: an even dinge and blotches of grey-tan (sweat, sunscreen, the lake's clay dust), most where it doesn't see the sky.
float fwGrime = fwDirt * fwW.y * saturate(0.2 + 0.8 * smoothstep(0.4, 0.7, fwGrimeN) * (0.5 + 0.5 * (1.0 - fwSky)));
AlbedoOut = lerp(AlbedoOut, AlbedoOut * 0.6 + float3(0.045, 0.038, 0.026), fwGrime);
RoughOut = lerp(RoughOut, 0.9, 0.4 * fwGrime);
// Pilling: the knit's fibres ball up in a share of 1.2 mm cells that grows with wear, pale and fuzzy (close up only).
float2 fwPc = fwP / 0.12;
float fwPh = frac(sin(dot(floor(fwPc), float2(17.9, 83.3))) * 43758.5);
float fwPill = fwNear * fwW.w * step(1.0 - 0.30 * fwTime - 0.15 * fwDirt, fwPh) * (1.0 - smoothstep(0.22, 0.38, length(frac(fwPc) - 0.5)));
float fwLum2 = dot(AlbedoOut, float3(0.3, 0.59, 0.11));
AlbedoOut = lerp(AlbedoOut, lerp(AlbedoOut, float3(fwLum2, fwLum2, fwLum2), 0.5) * 1.15 + 0.03, 0.7 * fwPill);
FuzzOut = saturate(FuzzOut + 0.35 * fwTime * fwW.w);
// Tide marks: dried sweat (and, on salt water, salt) leaves wavering pale lines with a darker edge above them, stacked
// round the cap's sweatband (its crown's lowest 4 cm: UV0.y under 0.35 of the unit mesh), 1.6 cm apart.
float fwRing = abs(frac((fwP.y + 1.5 * fwBlot) / 1.6) - 0.5);
float fwTideK = saturate((fwDirt - 0.2) / 0.5) * fwW2.x * (1.0 - smoothstep(0.1, 0.35, UV0.y)) * (0.5 + 0.5 * fwB);
float fwTide = fwTideK * smoothstep(0.44, 0.48, fwRing);
float fwTideIn = fwTideK * smoothstep(0.34, 0.42, fwRing) * (1.0 - smoothstep(0.42, 0.45, fwRing));
AlbedoOut = lerp(AlbedoOut, AlbedoOut * 0.8, 0.5 * fwTideIn);
AlbedoOut = lerp(AlbedoOut, float3(0.62, 0.60, 0.55), 0.3 * fwTide);
// Mildew: clusters of dark grey-green specks on gear put away wet (dirt past half, low Care): from afar the clusters as a
// shadow, close up the specks themselves.
float fwM;
FW_VN(fwP / 5.0 + 3.3, fwM);
float2 fwMc = fwP / 0.18;
float fwMh = frac(sin(dot(floor(fwMc), float2(19.3, 47.9))) * 4375.5);
float2 fwMo = float2(frac(fwMh * 7.1), frac(fwMh * 13.7)) * 0.5 - 0.25;   // each speck off its cell's centre
float fwSpeck = step(0.75, fwMh) * (1.0 - smoothstep(0.12, 0.25, length(frac(fwMc) - 0.5 - fwMo)));
float fwMil = fwW.z * saturate((fwDirt - 0.5) / 0.4) * (1.0 - saturate(Care)) * smoothstep(0.6, 0.8, fwM);
AlbedoOut = lerp(AlbedoOut, float3(0.030, 0.035, 0.025), fwMil * lerp(0.25, 0.9 * fwSpeck, fwNear));
#undef FW_VN
// FABRIC_WEAR <<<
return tn;
"""


def fabric_texture(name, src, kind):
    path = f"{FABRIC_FOLDER}/{name}"
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", src)
    task.set_editor_property("destination_path", FABRIC_FOLDER)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", False)
    ASSETS.import_asset_tasks([task])
    tex = unreal.load_asset(path)
    if kind == "normal":
        tex.set_editor_property("srgb", False)
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
    elif kind == "rough":
        tex.set_editor_property("srgb", False)
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_GRAYSCALE)
    unreal.EditorAssetLibrary.save_loaded_asset(tex)
    return tex


# Ultra audit item 7: the crew's loose cloth (the polo's hem and cuffs, Tools/blender/crew_looseness.py's vertex colour red)
# in the wind and lagging the boat's motion. World position offset, cm. Inputs: C the vertex colour (looseness = red where
# blue is 0: a polo built before crew_looseness.py carries the outfit's white colours and stays still), N the vertex normal, P world
# position (cm), T time (s), W the apparent wind (world, m/s), A the boat's acceleration (world, m/s^2); both are 0 on
# every instance the pawn doesn't drive (the life jacket, the cap), so nothing else moves.
#   - Flutter: a free edge flaps above an onset speed (about 3 m/s for a light knit), at a Strouhal frequency
#     f = St U / c (St 0.2, c the 10 cm flap), its amplitude about 0.15 c, as a wave running downwind at half the wind's
#     speed; and the edge trails downwind with the dynamic pressure.
#   - Lag: the flap on its own stiffness rings at about 4 Hz, so it hangs back from an acceleration a by a / omega^2.
FLUTTER_CODE = r"""
float L = C.r * (1.0 - C.b);
float3 Wv = W.xyz;
float U = length(Wv);
float3 wd = U > 0.01 ? Wv / U : float3(1, 0, 0);
const float c = 0.10;
float on = saturate((U - 3.0) / 3.0);
float f = 0.2 * U / c;
float k = 6.2832 * f / max(0.5 * U, 0.5);
float s = dot(P * 0.01, wd);
float flap = 0.15 * c * on * sin(6.2832 * f * T - k * s);
float3 trail = wd * 0.05 * c * saturate(U * U / 64.0);
float3 lag = -A.xyz / (6.2832 * 4.0 * 6.2832 * 4.0);
return L * (N * flap + trail + lag) * 100.0;
"""


# Texture loop, crew fabric (FABRIC_WEAR, docs/texloop-crewfabric): each instance's cloth kind and metres per UV unit. The
# vest's and the polo's UVs are in metres (build_vest.py, build_polo.py; the MetaHuman shorts about that); the cap's are in
# its unit mesh, placed at about 0.106 of it (SailboatPawn: a 11 cm head radius). Webbing and leather are left out (kind 0):
# the webbing is the webbing/rubber pass's.
FABRIC_WEAR_KIND = {"MI_Crew_PFDShell": (1, 1.0), "MI_Crew_Polo": (2, 1.0), "MI_Crew_PoloRib": (2, 1.0),
                    "MI_Crew_CapCloth": (3, 0.106), "MI_Crew_Shorts": (4, 1.0)}


def build_crew_fabric():
    """M_CrewFabric and its instances: the crew's polo, collar and cuffs, life jacket shell and cap."""
    if not all(os.path.isdir(os.path.join(FABRIC_RAW, k)) for k in FABRIC_SETS):
        unreal.log_warning("Crew fabric: no scans in Data/Fabrics/raw (Tools/fabrics/fetch_fabrics.sh); skipped")
        return
    texs = {}
    for k in FABRIC_SETS:
        base = os.path.join(FABRIC_RAW, k, f"{k}_2K-JPG")
        texs[k] = (fabric_texture(f"T_{k}_C", base + "_Color.jpg", "color"), fabric_texture(f"T_{k}_N", base + "_NormalDX.jpg", "normal"),
                   fabric_texture(f"T_{k}_R", base + "_Roughness.jpg", "rough"))
    path = f"{FABRIC_FOLDER}/M_CrewFabric"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    mat = ASSETS.create_asset("M_CrewFabric", FABRIC_FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("used_with_skeletal_mesh", True)
    mat.set_editor_property("two_sided", True)
    first = texs["Fabric070"]
    color = vector(mat, "Color", (0.05, 0.10, 0.30, 1), -1600, -300)
    tiling = scalar(mat, "Tiling", 8.0, -1900, 0)
    uv0 = node(mat, unreal.MaterialExpressionTextureCoordinate, -1900, -100)
    mul = node(mat, unreal.MaterialExpressionMultiply, -1700, -50)
    connect(uv0, "", mul, "A")
    connect(tiling, "", mul, "B")
    ta = node(mat, unreal.MaterialExpressionTextureSampleParameter2D, -1450, -150, parameter_name="AlbedoMap", texture=first[0])
    tn = node(mat, unreal.MaterialExpressionTextureSampleParameter2D, -1450, 100, parameter_name="NormalMap", texture=first[1])
    tn.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    tr = node(mat, unreal.MaterialExpressionTextureSampleParameter2D, -1450, 350, parameter_name="RoughMap", texture=first[2])
    tr.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE)
    for t in (ta, tn, tr):
        connect(mul, "", t, "UVs")
    depth = node(mat, unreal.MaterialExpressionPixelDepth, -1450, 600)
    wp = node(mat, unreal.MaterialExpressionWorldPosition, -1450, 700)
    F3, F1 = unreal.CustomMaterialOutputType.CMOT_FLOAT3, unreal.CustomMaterialOutputType.CMOT_FLOAT1
    c = custom(mat, FABRIC_CODE, ["C", "A", "Nt", "R", "AvgLum", "DetailAmount", "Strength", "RoughBase", "Sheen", "Depth", "WP", "UV0", "ChanPeriod", "ChanFront", "Age", "Care", "Kind", "UVm", "Nw"], F3, -900, 100,
               extra_outputs=[("AlbedoOut", F3), ("RoughOut", F1), ("FuzzOut", F1)])
    connect(color, "RGBA", c, "C")
    connect(ta, "RGB", c, "A")
    connect(tn, "RGB", c, "Nt")
    connect(tr, "R", c, "R")
    for i, (pname, default) in enumerate((("AvgLum", 0.41), ("DetailAmount", 0.8), ("Strength", 1.0), ("RoughBase", 0.85), ("Sheen", 0.5))):
        connect(scalar(mat, pname, default, -1200, 800 + 90 * i), "", c, pname)
    connect(depth, "", c, "Depth")
    connect(wp, "", c, "WP")
    connect(uv0, "", c, "UV0")
    connect(scalar(mat, "ChanPeriod", 0.0, -1200, 1300), "", c, "ChanPeriod")
    connect(scalar(mat, "ChanFront", 0.19, -1200, 1390), "", c, "ChanFront")
    # Texture loop, crew fabric (FABRIC_WEAR): the gear's Age (-1 unset: no wear) and Care, its cloth Kind, metres per UV unit;
    # the vertex normal for the sun's dose.
    for i, (pname, default) in enumerate((("Age", -1.0), ("Care", 0.5), ("Kind", 0.0), ("UVm", 1.0))):
        connect(scalar(mat, pname, default, -1200, 1480 + 90 * i), "", c, pname)
    connect(node(mat, unreal.MaterialExpressionVertexNormalWS, -1200, 1840), "", c, "Nw")
    slab = node(mat, unreal.MaterialExpressionSubstrateSlabBSDF, -400, 100)
    connect(c, "AlbedoOut", slab, "Diffuse Albedo")
    connect(node(mat, unreal.MaterialExpressionConstant3Vector, -700, 400, constant=unreal.LinearColor(0.04, 0.04, 0.04, 1)), "", slab, "F0")
    connect(c, "RoughOut", slab, "Roughness")
    connect(c, "", slab, "Normal")
    connect(c, "FuzzOut", slab, "Fuzz Amount")
    connect(c, "AlbedoOut", slab, "Fuzz Color")
    MEL.connect_material_property(slab, "", unreal.MaterialProperty.MP_FRONT_MATERIAL)
    # Ultra audit item 7: the loose cloth in the wind and the boat's motion (FLUTTER_CODE; the pawn sets WindWS and AccelWS
    # on the polo's instances each frame).
    fl = custom(mat, FLUTTER_CODE, ["C", "N", "P", "T", "W", "A"], F3, -400, 900)
    connect(node(mat, unreal.MaterialExpressionVertexColor, -800, 900), "", fl, "C")
    connect(node(mat, unreal.MaterialExpressionVertexNormalWS, -800, 1000), "", fl, "N")
    connect(node(mat, unreal.MaterialExpressionWorldPosition, -800, 1100), "", fl, "P")
    connect(node(mat, unreal.MaterialExpressionTime, -800, 1200), "", fl, "T")
    connect(vector(mat, "WindWS", (0, 0, 0, 0), -800, 1300), "RGBA", fl, "W")    # (vector parameters into Custom nodes via RGBA)
    connect(vector(mat, "AccelWS", (0, 0, 0, 0), -800, 1400), "RGBA", fl, "A")
    MEL.connect_material_property(fl, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    # Instances: (scan, colour, tiling, normal strength, base roughness, sheen). Tiling is per UV unit: the polo keeps the
    # T-shirt's UVs (about a metre of garment per unit), the gear's are in its unit size scaled to the sailor.
    for name, (k, col, tile, strength, rough, sheen) in {
        "MI_Crew_Polo": ("Fabric070", (0.05, 0.10, 0.30), 9.0, 0.55, 0.85, 0.45),     # round 11: a quieter knit
        "MI_Crew_PoloRib": ("Fabric070", (0.05, 0.10, 0.30), 16.0, 1.0, 0.85, 0.45),
        "MI_Crew_PFDShell": ("Fabric048", (0.02, 0.05, 0.25), 30.0, 0.35, 0.66, 0.25),  # round 11: less shiny
        "MI_Crew_Webbing": ("Fabric036", (0.13, 0.135, 0.14), 40.0, 1.0, 0.62, 0.3),     # Graphics G8: the vest's nylon webbing
        "MI_Crew_CapCloth": ("Fabric036", (0.72, 0.72, 0.72), 20.0, 0.5, 0.85, 0.5),
        "MI_Crew_Shorts": ("Fabric036", (0.30, 0.25, 0.16), 10.0, 0.7, 0.85, 0.45),     # cotton twill shorts (colour per sailor)
        "MI_Crew_ShoeLeather": ("Leather038", (0.28, 0.14, 0.06), 8.0, 0.8, 0.55, 0.1),  # oiled leather deck shoe uppers
    }.items():
        mpath = f"{FABRIC_FOLDER}/{name}"
        mi = unreal.load_asset(mpath) if unreal.EditorAssetLibrary.does_asset_exist(mpath) else \
            ASSETS.create_asset(name, FABRIC_FOLDER, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        MEL.set_material_instance_parent(mi, mat)
        MEL.set_material_instance_vector_parameter_value(mi, "Color", unreal.LinearColor(col[0], col[1], col[2], 1.0))
        chan = 0.10 if name == "MI_Crew_PFDShell" else 0.0   # Graphics G8: the vest's foam channels (its UVs are in metres round the torso)
        kind, uvm = FABRIC_WEAR_KIND.get(name, (0, 1.0))
        for pname, value in (("Tiling", tile), ("Strength", strength), ("RoughBase", rough), ("Sheen", sheen), ("AvgLum", FABRIC_SETS[k]), ("ChanPeriod", chan),
                             ("Kind", kind), ("UVm", uvm)):
            MEL.set_material_instance_scalar_parameter_value(mi, pname, value)
        for pname, t in zip(("AlbedoMap", "NormalMap", "RoughMap"), texs[k]):
            MEL.set_material_instance_texture_parameter_value(mi, pname, t)
        MEL.update_material_instance(mi)
        unreal.EditorAssetLibrary.save_loaded_asset(mi)

build(build_j22_fittings)
build(build_fleet_visibility)
build(build_boat_library)
build(build_crew_fabric)
build(build_gallery_materials)
build(build_ship_canvas)
build(build_sail_cloth)
build(build_telltale)
write_stamp()
unreal.log(f"Materials built: {len(BUILT)} builders")
