"""Waves at the shore, step 2 (docs/shore-wash/): the HLSL the water and the banks share, as text.

One wave clock (the ShoreWash parameter: x the clock in wave cycles, y the period in seconds, z the wave height in metres,
w on) drives three things that have to agree, so their code is one text pasted into each material's Custom node:

  M_WaterV4's pixels   the wave train that travels to the bank along the shore map's travel time (ShoreWash.h,
                       FShoreTravel), its foam, and the thin foam at the waterline            WATER_PIXEL, WATER_LAP
  M_WaterV4's vertices the water itself climbing the bank and draining with each wave              WATER_VERTEX
  the banks            what the water leaves: the wet band, the line of bubbles at its edge and the lace stranded
                       above it: M_Ground (Tools/envloop/ground/ground_hlsl.py) and M_ShoreEdge
                       (scripts/import_shore_edges.py)                                              bank()

The maths mirrors Sailing::FShoreWash (Source/SailingPhysics/Public/ShoreWash.h): keep them in step.
SailingSim.Visual.ShoreWash holds the C++; check_shore_wash.py runs this text on numpy against the same numbers.

PHASE, LEVEL, WET_TOP and BANK_CORE keep to the HLSL subset Tools/texloop/dock/hlsl_np.py runs (declarations,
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
# Gives: swWet (the wet band, 0..1) and swFoam (0..1).
BANK_CORE = PHASE + """
float swNz = max({NZ}, 0.05);
// The level comes from one nominal slope (FShoreWash::BreathSlope, as the water's own rise does), not the pixel's. A lidar
// bank's slope changes by the metre, and a level that followed it broke the band into patches (the PC's stills, Dec 3).
float swBeta = 0.1;
""" + LEVEL + WET_TOP + """
// The water itself climbs the bank (M_WaterV4's vertices rise by this level on land: WATER_VERTEX), so the bank draws
// only what the water leaves. (The first two cuts drew the sheet here, as tinted ground under a foam line: on the Mac's
// stills, Dec 3, it read as a grey kerb laid along the waterline, the same width everywhere.)
// The wet band: up to the highest of the last waves, its top ragged along the shore.
float swIn = step(-0.01, {HEIGHT}) * swOn;
float swHw = {HEIGHT} + 0.35 * swR2 * ({RAG} - 0.5);
float swWet = smoothstep(0.0, 0.02 + 0.08 * swR2, swTop - swHw) * swIn;
// (Feedback #29: only near-flat ground keeps a wet gloss; a sloping wet face mirrored the sky as a cream glow.)
float swFlat = smoothstep(0.88, 0.97, swNz);
{COL} = lerp({COL}, {COL} * 0.62, swWet);
{ROUGH} = lerp({ROUGH}, lerp(0.58, 0.42, swFlat), swWet);
// Foam, on ground only (nothing clings to a face steeper than about 40 degrees): beads of bubbles along the water's
// edge, a centimetre or two of height either side of it (seen through the last of the water too), brightest as the
// wave runs in; and the lace a wave strands between its top and the falling edge, thinning as it drains. Both are
// broken by the lace noise: an unbroken line read as a cord.
float swGround = smoothstep(0.6, 0.85, swNz);
float swEdgeAmt = swFr < 0.3 ? smoothstep(0.0, 0.15, swFr) : pow(saturate(1.0 - (swFr - 0.3) / 0.7), 1.6);
float swD = swZ - {HEIGHT};
float swEdge = exp(-abs(swD) / (0.06 * swSwing + 0.004));
float swLeft = saturate(1.0 + swD / (0.45 * swSwing + 0.01)) * step(swD, 0.0) * step({HEIGHT}, swNow);
float swFoam = saturate((0.3 + 0.7 * swEdgeAmt) * swEdge * (0.3 + 0.7 * {LACE}) + 0.4 * swEdgeAmt * {LACE} * swLeft) * swGround * swIn * {FOAM} * smoothstep(0.03, 0.14, swH);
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
    // Waves at the shore (docs/shore-wash/): the water itself climbs the bank and drains with each wave, so the real
    // surface meets the real ground wherever the level is (Tools/envloop/shore-wash/shore_wash.py; ShoreWash: clock in
    // cycles, period, wave height, on). On land (the map's depth 0) the surface takes the whole level
    // (FShoreWash::LandShare); over water it takes 0.4 of it (FShoreWash::BreathShare), gone by the depth the waves break
    // in: a dock's or a pier's stamp is 0.05 m and deeper, so the water round a piling only breathes. Only the vertices
    // in the shallows and on the land beside them do the work: a lake's waves break in under 0.9 m (FShoreWashDrive).
    // And only the land within about two cells of the water rises (the largest depth two cells either way: the map says
    // 0 for all land, so without this a hollow or a low lot anywhere inland flooded with every wave).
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
        float swLand = 1.0;
        [branch] if (sd < 0.05)
        {
            float2 swUV = float2(su.y, su.x);
            float swSe = 2.0 / 512.0;
            swLand = smoothstep(0.0, 0.02, sd + max(max(ShoreMap.SampleLevel(ShoreMapSampler, swUV + float2(0.0, swSe), 0).r, ShoreMap.SampleLevel(ShoreMapSampler, swUV - float2(0.0, swSe), 0).r),
                max(ShoreMap.SampleLevel(ShoreMapSampler, swUV + float2(swSe, 0.0), 0).r, ShoreMap.SampleLevel(ShoreMapSampler, swUV - float2(swSe, 0.0), 0).r)));
        }
        swRise = swZ * lerp(0.4 * (1.0 - smoothstep(0.0, swBreak, sd)), swLand, 1.0 - smoothstep(0.0, 0.05, sd)) * ShoreWash.w;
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
// the depth, breaks there (McCowan) and runs in as a bore that climbs the bank (the vertices' rise). Its foam rides the
// bore's front and thins out behind it; nothing here is anchored to the wind's frame or to a texture (sailing-feedback
// #30). The branch takes the water over the bank too (the map's depth is 0 there): no train, only the wash.
float swTp = max(ShoreWash.y, 0.5);
float swH = ShoreWash.z;
float swC0 = 9.81 * swTp / 6.2831853;
float swFeel = swC0 * swC0 / 9.81;                 // the depth the wave first feels the bed in
float swBreak = max(min(pow(max(0.5 * swH * pow(swFeel, 0.25) / 0.39, 1e-4), 0.8), 0.95 * swFeel), 0.05);
float2 swDx = ddx(p.xy), swDy = ddy(p.xy);
float swFoot = max(min(length(swDx), length(swDy)), max(length(swDx), length(swDy)) / 4.0);
float swFootL = max(length(swDx), length(swDy));
float swLap = 0.0;
[branch] if (ShoreWash.w > 0.0 && sd < swFeel)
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
    // Foam: how much of the water is covered, 0..1 (WATER_LAP draws that cover as lace). A broken wave runs in as a
    // bore: a narrow band of white water behind a soft, wavering front, within three waves' travel of the waterline (a
    // wide shelf isn't all surf). Its front reaches the waterline as the run-up starts (the same lag), so the foam that
    // crosses the last metre is the foam that climbs the bank. (A lake's 15 cm wavelets make a faint bore; it comes in
    // with the wave height, full from 30 cm. The PC's sheets, Dec 3: a hard front, a tail a fifth of a wave long and a
    // break depth that cut off in 7 cm drew flat wedges with straight sides.)
    float swBroken = (1.0 - smoothstep(0.5 * swBreak, 1.1 * swBreak, sd)) * (1.0 - smoothstep(1.5 * swTp, 3.0 * swTp, sm.g)) * smoothstep(0.35, 0.8, swDl);
    float swWob = 0.05 * sin(4.7 * p.x + 1.3 * p.y) + 0.035 * sin(8.9 * p.y - 3.1 * p.x);
    float swU = frac(ShoreWash.x + swPsi - {LAG} + sm.g / swTp + swWob);
    float swBore = lerp(0.16, saturate(1.8 * smoothstep(0.0, clamp(3.0 * swFoot / swLen, 0.1, 0.3), swU) * exp(-swU / 0.12)), swSeen);
    // And the wash at the water's edge, in step with the run-up: full over the bank the water has climbed (the map's
    // depth is 0 on land), gone a hand's depth out, and only within a metre or so of the waterline: the map is read a
    // cell away each way, and the wash is there only where one of those is land or far shallower than here. (A cell,
    // not less: the map's own zero line is the last land cell's centre, up to a metre inland of the real waterline, and
    // at half a cell the shelf's wash came in patches a metre apart, where the two lines happened to be close.)
    // (Depth alone painted a shelf a few centimetres deep white from side to side: the bulkhead lot on the PC, Dec 3, a
    // wide white band with dark holes. A slope from the map's differences would draw a second line at a shelf's outer
    // lip.) So a dock's stamp, 5 cm at its face, has no wash, only the bore's lace. Land further than a metre or so from
    // any water has none either. Far off, where a pixel is wider than the wash, the reach and the depth widen with the
    // pixel so the shore keeps a thin line that comes and goes with the waves (from 40 m the PC's sheets showed none,
    // then a trace).
    float swFr = frac(ShoreWash.x + swPsi - {LAG});
    float swEdgeAmt = swFr < 0.3 ? smoothstep(0.0, 0.15, swFr) : pow(saturate(1.0 - (swFr - 0.3) / 0.7), 1.6);
    float swR = min(1.0 + swFootL, 3.0) / ShoreRect.z;
    float4 swTap = 0.0;
    [branch] if (sd < 0.6) swTap = float4(ShoreMap.SampleLevel(ShoreMapSampler, float2(su.y, su.x) + float2(0.0, swR), 0).r, ShoreMap.SampleLevel(ShoreMapSampler, float2(su.y, su.x) - float2(0.0, swR), 0).r, ShoreMap.SampleLevel(ShoreMapSampler, float2(su.y, su.x) + float2(swR, 0.0), 0).r, ShoreMap.SampleLevel(ShoreMapSampler, float2(su.y, su.x) - float2(swR, 0.0), 0).r);
    float swGate = 1.0 - smoothstep(0.0, 0.3, min(min(swTap.x, swTap.y), min(swTap.z, swTap.w)) / max(sd, 1e-3));
    float swNear = smoothstep(0.0, 0.02, sd + max(max(swTap.x, swTap.y), max(swTap.z, swTap.w)));
    float swWash = exp(-max(sd, 0.0) / min(0.04 + 0.25 * swH + 0.35 * swFootL, 0.6)) * swGate * swNear * (0.15 + 0.85 * swEdgeAmt);
    swLap = max(swBore * swBroken * smoothstep(0.05, 0.3, swH), swWash * smoothstep(0.03, 0.14, swH)) * {FOAM} * ShoreWash.w;
}
""".replace("{LAG}", "%.2f" % LAG).replace("{FOAM}", "%.2f" % FOAM)

# After V4_SHADE's own lapping line (lap), its bubble noise (WB_NOISE, wb1..3) and patFade: the new foam takes over where
# the shore wash is on.
WATER_LAP = """
// Waves at the shore: the travelling foam (swLap, above: the cover) in place of the line that pulsed where it stood. It
// is drawn as lace, opaque where it is and clear where it isn't: the foam texture's own bubble films (T_FoamLace's R,
// the whitecaps' lace: FX_HEX, in the wind's frame and drifting with it as theirs), at the caps' scale (3.2 m a tile:
// cells a hand wide, for the first few metres) and four times that (cells half a metre wide with films that still show
// from a boat's length off), cut at a level the cover sets: a little foam is a few threads, a lot is a net with white
// knots. Only the cut is new; nothing is multiplied into a phase (sailing-feedback #30). While the waves are a lake's
// wavelets the cut stops at a net, and reaches white water only as they near 0.4 m.
// (What it has been, on the PC's and the Mac's stills, Dec 3: the cover times soft blobs of the wash's value noise, a
// grey film with dark holes, camouflage on the water; then a web cut from that noise's ridges, which read as lace along
// a beach's narrow line but as blotches with straight sides, the noise's 0.4 m lattice, on the bulkhead lot's wide
// shelf, at any cut.) Far off the lace fades to the cover itself.
float swLapDrawn = swLap;
[branch] if (swLap > 0.004 && patFade < 1.0)
{
    float2 fq = float2(dot(p.xy, wd), dot(p.xy, wn));
    float2 fgx = float2(dot(fdx, wd), dot(fdx, wn)), fgy = float2(dot(fdy, wd), dot(fdy, wn));
    float fDrift = 0.035 * WindP.z * 6.0;
    float3 swFine, swCoarse;
    FX_HEX(3.2, swFine);
    FX_HEX(12.8, swCoarse);
    float swCut = max(lerp(0.95, 0.0, swLap), lerp(0.30, 0.10, smoothstep(0.2, 0.4, ShoreWash.z)));
    swLapDrawn = lerp(max(smoothstep(swCut - 0.06, swCut + 0.06, swFine.r), smoothstep(swCut - 0.06, swCut + 0.06, swCoarse.r)), swLap, patFade);
}
lap = lerp(lap, swLapDrawn, ShoreWash.w);
"""

# Near-shore contact sheet. Uses the same run-up phase and wave travel
# time as WATER_PIXEL. The return ripple runs in the opposite direction.
CONTACT_WASH = """
float shoreAir = 0.0;
float shoreDamping = 0.0;
[branch] if (max(max(rockK,bankK),dockK) > 0.001)
{
    float2 swXY = p.xy;
""" + PHASE + """
    float edgeClock = ShoreWash.x + swPsi - {LAG};
    float energy = smoothstep(0.006,0.060,swH);
    float drive = energy * (0.52 + 0.48 * smoothstep(0.06,0.36,swH));
    float nearBed = 1.0 - smoothstep(0.09,0.46 + 0.78*swH,sd);
    float collision = max(rockK,bankK*nearBed) * (1.0 - dockK);
    float travel = min(sm.g/swTp,3.0);
    float advance = frac(edgeClock + travel);
    float ebb = frac(edgeClock - 0.68*travel - 0.18);
    float bore = smoothstep(0.0,0.14,advance) * (1.0 - smoothstep(0.17,0.65,advance));
    float back = smoothstep(0.0,0.12,ebb) * (1.0 - smoothstep(0.12,0.8,ebb));
    float active = lerp(0.38, max(bore,0.62*back), 1.0-patFade);
    // Draw small bubbles even when the offshore whitecap shader is idle.
    // Oscillate the sheet with the run-up instead of scrolling it up the bank.
    float2 washUV = p.xy + sm.ba*(0.21*sin(6.2831853*advance)) + float2(0.12,-0.08)*bubbles;
    float3 films = Texture2DSampleGrad(FoamTex,FoamTexSampler,washUV/2.37,fdx/2.37,fdy/2.37).rgb;
    float rag = lerp(saturate(0.68*films.r + 0.31*films.b + 0.51*bubbles),0.36,patFade);
    float impact = collision * drive * (0.35 + 0.65*active);
    float net = smoothstep(0.30,0.68,rag + 0.12*active);
    // White water is the thin skin. Entrained air lasts longer below
    // the collapsing crest. Avoid bright solid wedges over the rocks.
    float churn = saturate(rockK + bankK*nearBed);
    shoreDamping = saturate(0.88*dockK + churn*(0.94 - 0.50*net));
    lap *= 1.0 - saturate(0.87*dockK + churn*(0.94 - 0.53*net));
    lap = max(lap, impact*(0.045 + 0.94*net));
    shoreAir = saturate(collision * drive * (0.18 + 0.38*active + 0.38*rag));
    float returnWave = sin(6.2831853*ebb) * impact * (1.0-patFade);
    sx += returnWave*(0.12*sm.b + 0.055*sm.a);
    sy += returnWave*(0.12*sm.a - 0.055*sm.b);
}
""".replace("{LAG}", "%.2f" % LAG)

# After V4_SHADE's FoamTone is set for the caps, the wash and the hull: the shore's foam has one tone of its own. (A cap's
# tone is 1 where its mask is above zero and 0.5 beside it: the shore's wash showed that step as hard-edged ovals.)
WATER_TONE = """
FoamTone = lerp(FoamTone, 0.9, ShoreWash.w * saturate(lap * 3.0) * (1.0 - saturate(caps * 4.0)));
"""

# One phase for displacement, crest white water and the foam left behind.
BEACH_PHASE = """
// West-facing Bimini beaches. Travel time increases seaward, so constant
// phase follows the approaching crest. Keep the protected basin quiet.
float2 beachXY = p.xy - SurfAnchor.xy;
float coastT = dot(beachXY, float2(0.898, 0.44));
float coastD = dot(beachXY, float2(-0.44, 0.898));
float coastMask = smoothstep(-1150.0, -850.0, coastT) * (1.0 - smoothstep(1860.0, 2300.0, coastT))
    * (1.0 - smoothstep(24.0, 70.0, coastD - max(coastT - 800.0, 0.0) * 0.12));
float beachTp = max(ShoreWash.y, 1.2);
float beachH = ShoreWash.z;
float arrival = surfMap.g / beachTp;
float surf = coastMask * smoothstep(0.25, 0.78, surfMap.a) * smoothstep(0.012, 0.10, beachH)
    * (1.0 - smoothstep(2.2, 3.4, arrival)) * (1.0 - smoothstep(0.85, 1.45, sd));
float2 swXY = p.xy;
""" + PHASE + """
float beachCycle = ShoreWash.x + arrival + swPsi;
float crestT = frac(beachCycle - 0.13);
float crestH = min(0.39 * sd, 0.57 * beachH);
float breaking = surf * (1.0 - smoothstep(1.10 * beachH, 2.55 * beachH + 0.02, sd));
"""
BEACH_VERTEX = """
    [branch] if (SurfAnchor.w > 0.0 && ShoreWash.w > 0.0 && sd < 1.45)
    {
""" + BEACH_PHASE + """
        float fadeCrest = 1.0 - smoothstep(0.23, 0.55, spacing / (beachTp * sqrt(9.81 * max(sd, 0.08))));
        float phase = 6.2831853 * frac(beachCycle);
        swRise += fadeCrest * surf * crestH * sin(phase + 0.68 * sin(phase));
    }
"""
BEACH_PIXEL = """
float beachCover = 0.0;
[branch] if (SurfAnchor.w > 0.0 && ShoreWash.w > 0.0 && sd < 1.45)
{
    float4 surfMap = sm;
""" + BEACH_PHASE + """
    // White lip followed by a thinner, draining sheet. The existing foam
    // texture breaks the fractional cover into individual bubbles.
    float brokenFront = 0.5 + 0.5 * sin(coastT * 0.57 + sin(coastT * 1.11) + 6.2831853 * beachCycle);
    float age = frac(crestT + 0.032 * brokenFront);
    float front = smoothstep(0.0, 0.055, age) * (1.0 - smoothstep(0.11, 0.29, age));
    float trail = smoothstep(0.06, 0.18, age) * (1.0 - smoothstep(0.19, 0.88, age));
    float white = breaking * (front * 0.96 + trail * (0.21 + 0.22 * brokenFront));
    float rim = surf * (1.0 - smoothstep(0.08, 0.72, surfMap.g)) * (0.42 + 0.38 * brokenFront);
    beachCover = saturate(max(white, rim));
    swLap = max(swLap, beachCover);
}
"""
