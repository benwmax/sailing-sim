"""Shore plants in the wind and the wet world (docs/wet-world/, storm plan item 4): the HLSL the materials share, as text.

Pasted into Custom nodes by scripts/make_materials.py (M_ShorePlant, M_ShoreFoliageWind, the tree materials, M_Terrain,
M_WorldSurface, M_FarWeed) and Tools/envloop/ground/ground_hlsl.py (M_Ground). check_wet_world.py runs the text itself on
numpy (Tools/texloop/dock/hlsl_np.py: declarations, swizzles, one top-level ternary, no branches, no textures) and holds
it to its limits, and reads Source/SailingPhysics/Public/WetWorld.h so the numbers the game uploads mean what this text
expects. Every name starts with pw (plants in the wind) or wt (wet).

The wind (MPC_World.Wind, set by ASailingEnvironment each frame): xy the direction it blows toward, z its speed at the
camera (m/s, gusts in it), w the gust (0..1 over the mean). The wetness (MPC_World.Wetness, FGroundWetness): x Sheen, the
film of water while it rains; y Wet, the ground soaked dark; z Soak, the puddles. MPC_World.PlantWind scales every plant's
motion (0 with -SailingStillPlants, for compared stills).
"""

# ---------------------------------------------------------------------------------------------------------------------
# Gust waves. A gust is a patch of faster air a few tens of metres across that the wind carries downwind at about its
# own speed: over a field of grass or a reed bed it shows as a wave of bending (and of the blades' paler backs) running
# downwind. Smooth sines (not hashed noise) so the vertex and pixel shaders and every material agree at a place.
GUST_LEN = 14.0      # m: the patches' size along the wind
GUST_SPEED = 0.8     # share of the wind's speed they travel at (plus 1 m/s, so light air still moves them)
GUST_WRAP_M = 140.0  # m: the run wraps here (10 of the 14 m waves, 23 of the 2.3x harmonic: seamless, and float-exact)
# The waves' run is summed on the CPU (Sailing::FGustTravel -> MPC_World.GustTravel), never speed x time in the shader:
# with speed x T a change of wind jumps the phase by dU x T (hours of T: the whole bed whips at every puff).
# Needs: float2 pwXY (map metres), float2 pwDir (unit, toward), float pwU (m/s: the gate), float pwTravel (m: the run).
# Gives: pwG (0..1, 1 in a gust's core), pwGate (0..1: no waves in light air).
GUST = """
float pwAlong = dot(pwXY, pwDir);
float pwAcross = dot(pwXY, float2(-pwDir.y, pwDir.x));
float pwPh = (pwAlong - pwTravel) / {LEN};
float pwRaw = 0.5 + 0.35 * sin(6.2831853 * pwPh + 1.3 * sin(pwAcross / 23.0)) + 0.15 * sin(14.451326 * pwPh + pwAcross / 9.0 + 0.7);
float pwG0 = saturate(pwRaw);
float pwG = pwG0 * pwG0 * (3.0 - 2.0 * pwG0);
float pwGate = saturate((pwU - 3.0) / 6.0);
""".replace("{LEN}", "%.1f" % GUST_LEN)

# ---------------------------------------------------------------------------------------------------------------------
# Reeds and grass bend. Each point of a blade turns about the clump's foot (so blades keep their length and the tips drop
# as they lean): by a steady angle that grows with the wind (a cattail stands in a breeze and lies over in a gale), more
# in each gust wave, plus a quick flutter of its own. Turning the whole height by one angle overbends a short tuft, so
# the angle eases in over the first metre.
MAX_BEND = 0.85      # rad, about 50 deg: reeds flattened in a gale
BEND_WIND = 18.0     # m/s (35 kn) at which the steady lean reaches its full share
# The plants' motion range is per tier (SailingPlants::WindRangeM, MPC_World.PlantWindRange; -SailingPlantWindRange=<m>):
# the motion fades out over FADE_SHARE of it and the components stop running the vertex offset at the range itself. The
# storm budget's fallback is a shorter range on High before anything is cut (Medium's 80 m).
# Storm budget: 80 m vs 200 m measured as noise on the Mac (Dec 8, reed stand at 60 m, three alternating pairs: 22.08 vs
# 22.03 ms), so Medium 150 m, High and Ultra 300 m; then High 300 m cost +0.28 ms on the gate's slip view (at its 45 fps floor)
# and +0.19 ms at the reed stand, so High fell back to 150 m (Dec 8); with #907 merged the same view's four-way rerun
# (main 20.48 ms / 46.9 fps, 80 m 21.15, 150 m 20.78, 300 m 20.92, three rounds) put the ranges within noise, so High is 300 m. Change here and in ShorePlants.cpp.
PLANT_RANGE_M = {"Low": 0.0, "Medium": 150.0, "High": 300.0, "Ultra": 300.0}
FADE_SHARE = (0.69, 0.94)
MAX_HEIGHT = 2.4     # m: the tallest cattail stalk at its tallest scale
# Needs: GUST, float pwH (m above the clump's foot, world size), float pwRand (0..1, per clump), float pwDist (m to the
# camera), float pwOn (MPC_World.PlantWind), float pwRange (m, MPC_World.PlantWindRange).
# Gives: float3 pwOff (m, world: add to the vertex), pwTheta (rad, the tip's angle now).
BEND = """
float pwW = saturate(pwU / {BENDW});
float pwSteady = pwW * sqrt(pwW);
float pwFlut = 0.06 * saturate(pwU / 8.0) * sin(pwT * (5.0 + 3.0 * pwRand) + pwRand * 40.0 + 3.0 * pwG);
float pwTheta = min({MAXB} * pwSteady * (0.55 + 0.45 * pwG * pwGate + 0.15 * pwRand) + pwFlut * (0.6 + pwG), {MAXB});
float pwHc = min(max(pwH, 0.0), {MAXH});
float pwPhi = pwTheta * (0.4 + 0.6 * saturate(pwHc / 1.0));
float pwFade = (1.0 - smoothstep({F0} * max(pwRange, 1.0), {F1} * max(pwRange, 1.0), pwDist)) * pwOn * step(1.0, pwRange);
float pwSide = 0.12 * pwFlut * pwHc;
float3 pwOff = float3(pwDir * (pwHc * sin(pwPhi)) + float2(-pwDir.y, pwDir.x) * pwSide, pwHc * (cos(pwPhi) - 1.0)) * pwFade;
""".replace("{BENDW}", "%.1f" % BEND_WIND).replace("{MAXB}", "%.2f" % MAX_BEND).replace("{MAXH}", "%.1f" % MAX_HEIGHT) \
   .replace("{F0}", "%.2f" % FADE_SHARE[0]).replace("{F1}", "%.2f" % FADE_SHARE[1])

# The bent blades show their paler, drier backs: the gust waves read as light running across the grass even far off, where
# the blades are under a pixel and no longer move. Colour only (pixels), so it costs nothing in the vertex shader.
SHEEN = 0.22
# Needs: GUST, float3 col (the base colour, changed in place), float pwOn.
SHEEN_CODE = """
float pwSheen = {SHEEN} * pwG * pwGate * saturate(pwU / 12.0) * pwOn;
col = lerp(col, col * float3(1.35, 1.32, 1.12) + float3(0.02, 0.018, 0.008), pwSheen);
""".replace("{SHEEN}", "%.2f" % SHEEN)

# ---------------------------------------------------------------------------------------------------------------------
# Trees thrash. Visual V6's sway (lean with the square of the wind, a slow sway in each tree's own phase, leaves
# fluttering) is kept below a fresh breeze; on top: the gust waves rock each tree as they pass, and from about 21 kn the
# crowns whip about, more at the limb tips (VC.r), across the wind too, so a gale on the shore reads as violent.
THRASH_FROM = 11.0   # m/s (21 kn)
THRASH_FULL = 20.0   # m/s (39 kn)
MAX_LEAN = 1.1       # m: the steady lean at the limb tips stops here (it was speed^2 * 0.0022 without a cap)
# Needs: GUST, float speed, float2 wdir, float phase, float T, float s (VC.r), float Leaf, float VCg (VC.g).
# Gives: float3 off (m).
TREE_SWAY = """
float lean = min(speed * speed * 0.0022, {LEAN});
float osc = 0.6 * sin(T * (0.9 + 0.25 * sin(phase)) + phase) + 0.3 * sin(T * 2.3 + phase * 1.7);
float gw = saturate((speed - 4.0) / 8.0);
float thrash = saturate((speed - {T0}) / ({T1} - {T0}));
float sway = lean * (0.75 + 0.35 * osc + 0.5 * gw * (pwG - 0.5)) * s;
float whip = thrash * s * s * (0.6 * sin(T * (3.4 + 0.6 * sin(phase * 2.1)) + phase * 1.9 + 4.0 * pwG) + 0.4 * sin(T * 5.3 + phase * 3.7));
float3 off = float3(wdir * (sway + 0.35 * whip) + float2(-wdir.y, wdir.x) * (0.25 * whip), -0.25 * sway * s);
float flutter = Leaf * saturate(speed * 0.12) * 0.035 * (1.0 + 1.5 * thrash);
off += float3(sin(T * 9.0 + VCg * 40.0), cos(T * 7.3 + VCg * 31.0), sin(T * 8.1 + VCg * 17.0)) * flutter;
""".replace("{LEAN}", "%.2f" % MAX_LEAN).replace("{T0}", "%.1f" % THRASH_FROM).replace("{T1}", "%.1f" % THRASH_FULL)
# Leaf undersides (storm research, Dec 6: the trees moved about as on main, and from the water motion is under a pixel).
# In a gust the leaves flip and a crown goes pale for a second or two; the pale band runs along the shore with the gust wave,
# and as a colour change it reads at any distance. TREE_FLIP runs in the trees' vertex code after GUST and TREE_SWAY (needs
# pwG, pwGate, speed, s, PlantOn) and writes the Custom node's Flip output (0..1, carried to the pixels by a vertex
# interpolator); FLIP_TONE turns the leaf colour c toward the pale, grey-green underside by it.
FLIP_FROM = 7.0      # m/s (14 kn): leaves start to turn over in the gusts
FLIP_FULL = 13.0     # m/s (25 kn): every passing gust turns the crowns
FLIP_LEN = 70.0      # m: the gusts' size the crowns read (divides GUST_WRAP_M)
FLIP_MAX = 0.75      # share of the way to the underside colour at the height of a gust (a sunlit crown about a third brighter)
# Dec 6 eye check (p901j): the flip reached every crown but read under half a grey level at 150 m in a 9-14 m/s storm, so the
# whole wind turns some leaves (0.35 between gusts) and a gust's core all of them, toward a paler underside (x2.2 luminance).
# Dec 8 fair-weather check (p901i2, 20 kn sun): that read as grey leopard spots on every tree, never moving. Now a crown
# turns as one with the gust wave (no per-card factor; trees still differ by place), only from 14 kn, 0.15 between gusts,
# toward an underside 1.45x as bright that keeps some green (about +1/3 at full in sun).
# PlantWind (PlantOn) above 1.5 is -SailingDebugFlip: Flip 2, every crown that draws these materials turns magenta (a check
# that the value reaches the pixels: the Dec 6 forced-flip still showed no change). FLIP_TONE also reads PlantWind in the
# pixel shader (PlantPx): a crown that goes CYAN gets the flag but not the vertex value (the interpolator is lost on the
# way); one that stays green never got the flag or doesn't draw these materials.
TREE_FLIP = """
// p901k: the shore trees' own wind (the far map, in the land's lee) left the flip near zero in a storm; leaves turn in the
// wind over the crowns, so the flip takes at least 0.8 of the open wind (openSpeed: MPC_World.Wind's, before the far map).
float fU = max(speed, 0.8 * openSpeed);
// Dec 8: a crown turns as one, so it reads the gusts at their real size, a 70 m wave (half the 140 m wrap: seamless), not
// the reeds' 14 m one (that flickered tree by tree at 1.5 s): a pale wash spans several crowns and takes 7-9 s to pass.
float flG0 = saturate(0.5 + 0.5 * sin(6.2831853 * (pwAlong - pwTravel) / {FL} + 1.3 * sin(pwAcross / 60.0)));
float flG = flG0 * flG0 * (3.0 - 2.0 * flG0);
Flip = PlantOn > 1.5 ? 2.0 : PlantOn * lerp(0.15, 1.0, smoothstep(0.3, 0.8, flG)) * saturate((fU - {F0}) / ({F1} - {F0}));
""".replace("{F0}", "%.1f" % FLIP_FROM).replace("{F1}", "%.1f" % FLIP_FULL).replace("{FL}", "%.1f" % FLIP_LEN)
FLIP_TONE = """
float flipLum = dot(c, float3(0.3, 0.59, 0.11));
c = lerp(c, lerp(flipLum * float3(1.0, 1.1, 0.95), c, 0.4) * 1.45, {MAX} * saturate(Flip));   // keeps some of the leaf's own green
c = PlantPx > 1.5 ? float3(0.0, 1.0, 1.0) : c;
c = Flip > 1.5 ? float3(1.0, 0.0, 1.0) : c;
""".replace("{MAX}", "%.2f" % FLIP_MAX)
# The material's max_world_position_offset_displacement (cm) for the trees and the plants: what the code above can reach.
TREE_MAX_WPO_CM = 220.0
PLANT_MAX_WPO_CM = 220.0

# ---------------------------------------------------------------------------------------------------------------------
# The wet world. Rain darkens porous ground (soil, sand, wood, concrete) and hardly paints or grass; while it falls a film
# of water makes flat ground glossy (a slope sheds it and stays damp and dull: #804's rule, the cream glow on shaded banks);
# in steady rain puddles gather in the low spots of flat bare ground, mirror-smooth, and they are the last to dry.
PUDDLE_ROUGH = 0.07
FILM_ROUGH = 0.30
# For the land materials (M_Ground and M_Terrain).
# Needs: float4 Wetness, float3 base, float rough, float dark (0..1, how much this ground darkens wet), float rwet (its wet
# roughness), float wtNz (the ground's normal z), float wtLow (0..1: 1 in a low spot, slow noise), float wtBare (0..1: 1 on
# bare ground where water can stand, 0 on grass and under the water), float wtDry (0..1: 1 above the water, 0 under it).
# Gives: base and rough changed, wtPud (0..1, a puddle here: the caller flattens its normal).
GROUND = """
float wtFlat = smoothstep(0.88, 0.97, wtNz);
float wtWet = saturate(Wetness.y) * wtDry;
float wtFilm = saturate(Wetness.x) * wtDry;
base *= 1.0 - dark * wtWet * (0.75 + 0.25 * wtFlat);
// The film glosses bare flats to {FILM}; grass keeps its own wet roughness (a soaked lawn read as silver at {FILM}: eye check Dec 6).
float wtR = lerp(0.62, lerp(rwet, min(rwet, {FILM}), wtBare), wtFlat);
rough = lerp(rough, min(rough, wtR), max(wtFilm, 0.35 * wtWet));
float wtPud = saturate((wtLow - 1.0 + 0.5 * saturate(Wetness.z)) / 0.08) * smoothstep(0.95, 0.99, wtNz) * wtBare * wtDry;
base *= 1.0 - 0.3 * wtPud;
rough = lerp(rough, {PUD}, wtPud);
""".replace("{FILM}", "%.2f" % FILM_ROUGH).replace("{PUD}", "%.2f" % PUDDLE_ROUGH)

# For the generated world's surfaces (M_WorldSurface: docks, decks, roofs, walls, roads). How porous a surface is comes
# from its dry roughness (rough wood, concrete and asphalt darken; gloss paint, glass and metal don't); faces that look up
# (decks, roads, roofs) take the film's gloss, walls only darken, a little.
# Needs: float4 Wetness, float3 col, float rough, float wtUp (0..1, how much the face looks up), float wtGlow (0 or 1 on lamps).
# Gives: col and rough changed.
SURFACE = """
float wtPor = saturate((rough - 0.45) / 0.4) * (1.0 - wtGlow);
float wtW = saturate(Wetness.y) * (0.45 + 0.55 * wtUp);
col *= 1.0 - 0.38 * wtPor * wtW;
float wtF = saturate(Wetness.x) * wtUp * (1.0 - wtGlow);
rough = lerp(rough, min(rough, 0.18 + 0.2 * (1.0 - wtUp)), max(wtF, 0.3 * wtW * wtUp));
"""

# Bark goes nearly black and a little glossy in rain; leaves take a sheen.
# Needs: float4 Wetness, float3 col, float rough. Gives: col and rough changed.
BARK = """
col *= 1.0 - 0.45 * saturate(Wetness.y);
rough = lerp(rough, min(rough, 0.45), saturate(Wetness.x));
"""
LEAF_WET_ROUGH = 0.38


def mpc_names():
    """MPC_World parameters this text reads: (scalars, vectors)."""
    return ("PlantWind",), ("Wetness",)
