"""Waves at the shore, step 2 (docs/shore-wash/): the HLSL the water and the banks share, as text.

One wave clock (the ShoreWash parameter: x the clock in wave cycles, y the period in seconds, z the wave height in metres,
w on) drives three things that have to agree, so their code is one text pasted into each material's Custom node:

  M_WaterV4's pixels   the wave train that travels to the bank along the shore map's travel time (ShoreWash.h,
                       FShoreTravel), its foam, and the thin foam at the waterline            WATER_PIXEL, WATER_LAP
  M_WaterV4's vertices the waterline's own small rise and fall                                 WATER_VERTEX
  the banks            the sheet of water that runs up and drains, its foam edge and the wet band it leaves behind:
                       M_Ground (Tools/envloop/ground/ground_hlsl.py) and M_ShoreEdge (scripts/import_shore_edges.py)   bank()

The maths mirrors Sailing::FShoreWash (Source/SailingPhysics/Public/ShoreWash.h): keep them in step.
SailingSim.Visual.ShoreWash holds the C++; check_shore_wash.py runs this text on numpy against the same numbers.

PHASE, LEVEL, BREATH, WET_TOP and BANK_CORE keep to the HLSL subset Tools/texloop/dock/hlsl_np.py runs (declarations,
.x .y .z swizzles, one top-level ternary, no macros, no branches), so check_shore_wash.py runs the shader's own text. A
caller wraps them in its own [branch]. Every name starts with sw.
"""

# Tuning (Bean, Dec 3 2026, from the browser preview): foam strength 0.7, the wet band dries in 12 s.
FOAM = 0.7
DRY_SECONDS = 12.0
# The run-up starts this share of a cycle after the wave's phase at the waterline is zero: just before its crest arrives.
LAG = 0.13

# Along the shore each wave arrives a little early or late: swPsi, in cycles. Smooth sines on a 64 m tile, not hashed
# noise: the water and the bank are different materials and must get the same number at the same place.
# Needs: float2 swXY (map metres).
PHASE = """
float2 swQ = frac(swXY / 64.0);
float swPsi = 0.10 * sin(6.2831853 * (3.0 * swQ.x + 2.0 * swQ.y)) + 0.07 * sin(6.2831853 * (5.0 * swQ.y - 2.0 * swQ.x) + 1.7);
"""

# The water's level on a bank of slope swBeta (FShoreWash::For and Level): Stockdon's set-up and swash, the swash held to
# what a bore can cover in the time it has to run in, each wave its own size (FShoreWash::SizeAt), fast in and slow out.
# Needs: PHASE, float swClock, swTp, swH, swBeta.
# Gives: swFr (where this wave is in its cycle), swS0/1/2 (this wave's size and the two before), swZ (the level now, m).
LEVEL = """
float swCyc = swClock + swPsi - {LAG};
float swN = floor(swCyc);
float swFr = swCyc - swN;
float swHL = swH * 9.81 * swTp * swTp / 6.2831853;
float swB = min(max(swBeta, 0.02), 0.3);
float swSet = 0.35 * swB * sqrt(swHL);
float swSwing = min(sqrt(swHL * (0.563 * swB * swB + 0.004)), 0.6 * swB * swTp * sqrt(9.81 * swH));
float swR2 = 1.1 * (swSet + 0.5 * swSwing);
float swSa = 5.0 * swQ.x - 3.0 * swQ.y;
float swSb = 2.0 * swQ.x + 7.0 * swQ.y;
float swS0 = 0.55 + 0.75 * saturate(0.5 + 0.3 * sin(6.2831853 * (swN * 0.3818359375 + swSa)) + 0.2 * sin(6.2831853 * (swN * 0.1533203125 - swSb) + 1.1));
float swS1 = 0.55 + 0.75 * saturate(0.5 + 0.3 * sin(6.2831853 * ((swN - 1.0) * 0.3818359375 + swSa)) + 0.2 * sin(6.2831853 * ((swN - 1.0) * 0.1533203125 - swSb) + 1.1));
float swS2 = 0.55 + 0.75 * saturate(0.5 + 0.3 * sin(6.2831853 * ((swN - 2.0) * 0.3818359375 + swSa)) + 0.2 * sin(6.2831853 * ((swN - 2.0) * 0.1533203125 - swSb) + 1.1));
float swStroke = swFr < 0.3 ? sin(swFr * 5.2359878) : pow(saturate(cos((swFr - 0.3) * 2.2439948)), 1.3);
float swZ = swSet + swSwing * (0.5 * swS0 * swStroke - 0.12);
""".replace("{LAG}", "%.2f" % LAG)

# What the water surface itself does at the bank (M_WaterV4's vertices): 0.4 of the level on a 1 in 10 bank. A wall or
# a steep face sees only this (no sheet climbs a bulkhead).
# Needs: LEVEL. Gives: swBreath (m).
BREATH = """
float swSet1 = 0.035 * sqrt(swHL);
float swSwing1 = min(0.0981326 * sqrt(swHL), 0.06 * swTp * sqrt(9.81 * swH));
float swBreath = 0.4 * (swSet1 + swSwing1 * (0.5 * swS0 * swStroke - 0.12));
"""

# How high the bank is still wet: the highest of this wave so far and the tops of the two before it, each falling as it
# dries (FShoreWash::WetTop).
# Needs: LEVEL. Gives: swTop (m).
WET_TOP = """
float swFall = max(swR2, 0.01) * swTp / {DRY};
float swNow = swFr < 0.3 ? swZ : swSet + swSwing * (0.5 * swS0 - 0.12) - swFall * (swFr - 0.3);
float swTop = max(max(swNow, swZ), max(swSet + swSwing * (0.5 * swS1 - 0.12) - swFall * (swFr + 0.7), swSet + swSwing * (0.5 * swS2 - 0.12) - swFall * (swFr + 1.7)));
""".replace("{DRY}", "%.1f" % DRY_SECONDS)

# The bank. Needs: float2 swXY; float swClock, swTp, swH, swOn (0..1); and the caller's names:
#   {HEIGHT} metres above the calm water, {NZ} the surface normal's up component, {COL} float3 base colour and {ROUGH}
#   roughness (both changed in place), {LACE} 0..1 patchy noise a decimetre across, {RAG} 0..1 noise half a metre across.
BANK_CORE = PHASE + """
float swNz = max({NZ}, 0.05);
// The level comes from one nominal slope (FShoreWash::BreathSlope, as the water's own rise does), not the pixel's. A lidar
// bank's slope changes by the metre, and a level that followed it broke the sheet into patches (the PC's stills, Dec 3).
float swBeta = 0.1;
""" + LEVEL + BREATH + WET_TOP + """
// A sheet runs up ground; on a face steeper than about 40 degrees the water only rises and falls.
float swGround = smoothstep(0.6, 0.85, swNz);
float swLevel = lerp(swBreath, swZ, swGround);
float swWetTop = lerp(swBreath, swTop, swGround);
float swHh = {HEIGHT} + 0.10 * swSwing * ({RAG} - 0.5);
float swIn = step(-0.01, {HEIGHT}) * swOn;
float swSheet = smoothstep(0.0, 0.004 + 0.03 * swSwing, swLevel - swHh) * swIn;
float swWet = smoothstep(0.0, 0.02 + 0.08 * swR2, swWetTop - swHh) * swIn * (1.0 - swSheet);
// (Feedback #29: only near-flat ground keeps a wet gloss; a sloping wet face mirrored the sky as a cream glow.)
float swFlat = smoothstep(0.88, 0.97, swNz);
{COL} = lerp({COL}, {COL} * 0.62, swWet);
{ROUGH} = lerp({ROUGH}, lerp(0.58, 0.42, swFlat), swWet);
{COL} = lerp({COL}, {COL} * float3(0.52, 0.56, 0.54), swSheet);
{ROUGH} = lerp({ROUGH}, lerp(0.5, 0.30, swFlat), swSheet);
// Foam: a thin bright line at the edge of the water running in (it comes in over the first 15% of the cycle and thins
// as it drains; a few centimetres wide on a 1 in 10 bank), and a little lace over the sheet behind it while it runs.
// (The PC's stills, Dec 3: lace at a third over a sheet 0.4 as dark as the sand read as camouflage, not water.)
float swEdgeAmt = swFr < 0.3 ? smoothstep(0.0, 0.15, swFr) : pow(saturate(1.0 - (swFr - 0.3) / 0.7), 1.6);
float swEdge = exp(-max(swLevel - swHh, 0.0) / (0.03 * swR2 + 0.002)) * smoothstep(0.0, 0.0015, swLevel - swHh) * swIn;
float swBody = 0.3 + 0.6 * smoothstep(0.0, 0.1, swFr) * (1.0 - smoothstep(0.3, 0.45, swFr));
float swFoam = saturate(swEdgeAmt * swEdge + 0.12 * swBody * {LACE} * swSheet) * swGround * {FOAM} * smoothstep(0.03, 0.14, swH);
{COL} = lerp({COL}, float3(0.74, 0.76, 0.74), swFoam);
{ROUGH} = lerp({ROUGH}, 0.9, swFoam);
""".replace("{FOAM}", "%.2f" % FOAM)


def bank(height, nz, col, rough, lace, rag):
    """BANK_CORE with a material's own names."""
    return (BANK_CORE.replace("{HEIGHT}", height).replace("{NZ}", nz).replace("{COL}", col).replace("{ROUGH}", rough)
            .replace("{LACE}", lace).replace("{RAG}", rag))


# M_WaterV4's vertices (V4_WPO, inside its shore branch where sd is the shore map's depth). Gives: swRise (m), declared
# by the caller as 0 before the branch.
WATER_VERTEX = """
    // Waves at the shore (docs/shore-wash/): the waterline rises and falls with each wave, so the water itself meets
    // the sheet the bank's material draws (Tools/envloop/shore-wash/shore_wash.py; ShoreWash: clock in cycles, period,
    // wave height, on). Only the vertices in the shallows and on the land beside them do the work: a lake's waves break
    // in under 0.9 m (FShoreWashDrive's limits).
    [branch] if (ShoreWash.w > 0.0 && sd < 0.9)
    {
        float swTp = max(ShoreWash.y, 0.5);
        float swH = ShoreWash.z;
        float swC0 = 9.81 * swTp / 6.2831853;
        float swFeel = swC0 * swC0 / 9.81;
        float swBreak = max(min(pow(max(0.5 * swH * pow(swFeel, 0.25) / 0.39, 1e-4), 0.8), 0.95 * swFeel), 0.05);
        float2 swXY = p.xy;
        float swClock = ShoreWash.x;
        float swBeta = 0.1;
""" + PHASE + LEVEL + """
        swRise = 0.4 * swZ * (1.0 - smoothstep(0.0, swBreak, sd)) * ShoreWash.w;
    }
"""

# M_WaterV4's pixels (V4_SHADE, after the shore's own slope scaling). Needs p, sd, sm (the shore map's float4 at this
# pixel: depth, seconds to the waterline, the travel direction north and east), sx, sy. Gives swLap (the travelling foam,
# before its lace) and adds the wave train's slopes to sx, sy.
WATER_PIXEL = """
// Waves at the shore (docs/shore-wash/, Tools/envloop/shore-wash/shore_wash.py): the mesh is half a metre to eight metres
// a vertex, too coarse for a wave train two to four metres long, so the pixels draw it. Its crests are lines of equal
// travel time to the waterline (the shore map's G, FShoreTravel), so they bend to the bed: they lag over a shelf, wrap a
// point and a rock. Each wave leans forward as it shoals (fast up, slow down), grows by Green's law until it is 0.78 of
// the depth, breaks there (McCowan) and runs in as a bore that dies at the waterline. Its foam rides the broken crests
// and thins out; nothing here is anchored to the wind's frame or to a texture (sailing-feedback #30).
float swTp = max(ShoreWash.y, 0.5);
float swH = ShoreWash.z;
float swC0 = 9.81 * swTp / 6.2831853;
float swFeel = swC0 * swC0 / 9.81;                 // the depth the wave first feels the bed in
float swBreak = max(min(pow(max(0.5 * swH * pow(swFeel, 0.25) / 0.39, 1e-4), 0.8), 0.95 * swFeel), 0.05);
float2 swDx = ddx(p.xy), swDy = ddy(p.xy);
float swFoot = max(min(length(swDx), length(swDy)), max(length(swDx), length(swDy)) / 4.0);
float swLap = 0.0;
[branch] if (ShoreWash.w > 0.0 && sd > 0.0 && sd < swFeel)
{
    float2 swXY = p.xy;
""" + PHASE + """
    float swC = sqrt(9.81 * clamp(sd, 0.08, 1.5));     // FShoreTravel::SpeedAt
    float swLen = swC * swTp;
    // Before the pixel is too big for the wave, it fades to flat water and its foam to the foam's mean (as patFade).
    float swSeen = 1.0 - smoothstep(0.12, 0.3, swFoot / swLen);
    float swShoal = saturate((swFeel - sd) / max(swFeel - swBreak, 0.01));
    float swLean = 0.7 * swShoal;
    float swTh = 6.2831853 * frac(ShoreWash.x + sm.g / swTp + swPsi);
    float swSn, swCs;
    sincos(swTh, swSn, swCs);
    float swForm = sin(swTh + swLean * swSn);
    float swRate = cos(swTh + swLean * swSn) * (1.0 + swLean * swCs);
    float swAmp = min(0.35 * swH * pow(swFeel / max(sd, 0.02), 0.25), 0.39 * sd);
    // Two shores' trains meet where the travel direction turns over (mid-channel, behind a rock): no train there.
    float swDl = length(sm.ba);
    float2 swDir = sm.ba / max(swDl, 1e-3);
    // The sea's own waves die inside 0.6 m of water (V4_WPO); this train takes over from them as the bed comes up.
    float swOn = ShoreWash.w * swSeen * smoothstep(0.35, 0.8, swDl) * (1.0 - smoothstep(0.5 * swFeel, swFeel, sd));
    // The surface falls toward the shore ahead of a crest: slope = -amplitude x rate x wavenumber along the travel.
    float swSlope = clamp(-swAmp * swRate * 6.2831853 / swLen, -0.6, 0.6) * swOn;
    sx += swSlope * swDir.x; sy += swSlope * swDir.y;
    // Foam: on the broken crests, within three waves' travel of the waterline (a wide shelf isn't all surf), gone at
    // zero depth where the bank's sheet takes over; and a thin wash at the waterline in step with the bank's run-up.
    float swBroken = (1.0 - smoothstep(0.8 * swBreak, swBreak, sd)) * saturate(sd / (0.15 * swBreak)) * (1.0 - smoothstep(1.5 * swTp, 3.0 * swTp, sm.g));
    float swCrest = 0.22 + 0.78 * lerp(0.42, smoothstep(-0.1, 0.7, swForm), swSeen);
    float swFr = frac(ShoreWash.x + swPsi - {LAG});
    float swEdgeAmt = swFr < 0.3 ? smoothstep(0.0, 0.15, swFr) : pow(saturate(1.0 - (swFr - 0.3) / 0.7), 1.6);
    // (At least the last 0.3 m of depth: a lidar shelf drops to that in a pace, and the PC's stills showed no line at all.)
    float swWash = (1.0 - smoothstep(0.0, max(0.35 * swBreak, 0.3), sd)) * (0.3 + 0.7 * swEdgeAmt);
    // (A lake's 15 cm wavelets leave a thin line at the bank, not a band of surf: the broken crests' foam comes in with
    // the wave height, full from 35 cm.)
    swLap = max(swCrest * swBroken * smoothstep(0.05, 0.35, swH), swWash * smoothstep(0.03, 0.14, swH)) * {FOAM} * ShoreWash.w * smoothstep(0.35, 0.8, swDl);
}
""".replace("{LAG}", "%.2f" % LAG).replace("{FOAM}", "%.2f" % FOAM)

# After V4_SHADE's own lapping line (lap) and its bubble noise: the new foam takes over where the shore wash is on.
WATER_LAP = """
// Waves at the shore: the travelling foam (swLap, above) in place of the line that pulsed where it stood, broken by the
// same soft bubble noise.
lap = lerp(lap, swLap * (0.45 + 0.55 * bubbles), ShoreWash.w);
"""
