// Veyrholm cover for the fleet's running rigging. Age and Care drive the optional wear layer.
// UV.x runs five diameters per repeat, UV.y runs once round the sheath.
// Colourways are stored in sRGB bytes on a linear, unfiltered texture.
float uLook = (clamp(look, 0.0, 15.0) + 0.5) / 16.0;
float3 body = pow(Texture2DSample(Lut, LutSampler, float2(uLook, 0.125)).rgb, 2.2);
float3 tracer = pow(Texture2DSample(Lut, LutSampler, float2(uLook, 0.375)).rgb, 2.2);
float3 pattern = Texture2DSample(Lut, LutSampler, float2(uLook, 0.625)).rgb;
float4 cover = Texture2DSample(BraidM, BraidMSampler, UV);
float3 c = lerp(body, tracer, saturate(dot(pattern, cover.gba)));
float cavity = 1.0 - cover.r;
// Texture loop (docs/texture-loop/rope.md): wear from the boat's Age (years) and Care (0 neglected .. 1 kept), split into
// time (sun fade: care can't undo it) and dirt (grime, fuzz, mildew: care removes it). Rope is a consumable: a kept boat
// replaces her lines every few seasons, so the rope's own age is capped by care. Age < 0 (unset): the offshore finish from the
// Fade and Dirt parameters. Tools/rope/rope_wear.py is this code's numpy twin: change one, change the other.
float fuzz = 0.0;
if (Age >= 0.0)
{
    float cr = saturate(Care);
    float ra = min(Age, 3.0 + 12.0 * (1.0 - cr));       // the rope's own age: replaced every 3 years kept, 15 not
    float tK = saturate(0.25 * (1.0 - exp(-ra / 0.75)) + 0.75 * (1.0 - exp(-ra / 18.0)));    // wear.py time_k
    float dK = saturate((1.0 - exp(-ra)) * (0.15 + 0.85 * (1.0 - cr)));                        // wear.py dirt_k
    float fade = saturate(0.35 * tK + 0.1 * dK);      // polyester dyes hold: a club boat's red is still red
    fuzz = saturate(0.45 * tK + 0.75 * dK);
    float mildew = max((dK - 0.6) / 0.4, 0.0) * (1.0 - cr);
    // sun fade: dyes go pale and grey (red toward pink, blue toward slate, white toward ivory grey)
    float lumR = dot(c, float3(0.2126, 0.7152, 0.0722));
    c = lerp(c, saturate(lumR * 0.75 + 0.12) * float3(1.0, 0.985, 0.94), 0.55 * fade);
    // grime: grey-brown in the whole cover, darker in the weave and in patches along the line (cleats, fairleads)
    float2 pq = float2(UV.x * 0.9, 3.1 * look);
    float2 pci = floor(pq), pf = frac(pq);
    pf = pf * pf * (3.0 - 2.0 * pf);
    float h00 = frac(sin(dot(pci, float2(12.9898, 78.233)) + 1.7) * 43758.5453), h10 = frac(sin(dot(pci + float2(1, 0), float2(12.9898, 78.233)) + 1.7) * 43758.5453);
    float h01 = frac(sin(dot(pci + float2(0, 1), float2(12.9898, 78.233)) + 1.7) * 43758.5453), h11 = frac(sin(dot(pci + float2(1, 1), float2(12.9898, 78.233)) + 1.7) * 43758.5453);
    float patch = lerp(lerp(h00, h10, pf.x), lerp(h01, h11, pf.x), pf.y);
    float2 sq = float2(UV.x * 4.0, UV.y * 2.0 + 7.0 * look);                 // dark smudges a hand or cleat left
    float2 si = floor(sq), sf = frac(sq);
    sf = sf * sf * (3.0 - 2.0 * sf);
    float s00 = frac(sin(dot(si, float2(12.9898, 78.233)) + 2.9) * 43758.5453), s10 = frac(sin(dot(si + float2(1, 0), float2(12.9898, 78.233)) + 2.9) * 43758.5453);
    float s01 = frac(sin(dot(si + float2(0, 1), float2(12.9898, 78.233)) + 2.9) * 43758.5453), s11 = frac(sin(dot(si + float2(1, 1), float2(12.9898, 78.233)) + 2.9) * 43758.5453);
    float smudge = saturate(lerp(lerp(s00, s10, sf.x), lerp(s01, s11, sf.x), sf.y) * 2.2 - 1.2);
    float g = saturate(0.8 * dK * (0.45 + 0.6 * patch + 1.2 * smudge));
    c = lerp(c, c * float3(0.52, 0.50, 0.45) + float3(0.012, 0.011, 0.008), g);
    c *= 1.0 - 0.5 * sqrt(0.8 * dK) * cavity;                // dirt in the weave first: visible after a few months
    // mildew: dark grey-green specks in the weave of a neglected line
    float sp = frac(sin(dot(floor(UV * float2(90.0, 60.0)), float2(12.9898, 78.233)) + 5.3) * 43758.5453);
    float mil = mildew * step(0.93, sp) * saturate(cavity * 2.0);
    c = lerp(c, float3(0.035, 0.040, 0.028), 0.7 * mil);
    c = lerp(c, float3(0.19, 0.20, 0.16), 0.45 * mildew);   // a grey-green film over a line left out for years
}
else
{
    c = lerp(c, float3(.62, .6, .55), Fade*.13);
    c = lerp(c, float3(.11, .095, .07), Dirt*(.08+.41*cavity));
}

// Two directions of bundled yarn. Soften the over/under change, then
// fade the fibre glints before the larger ridges disappear into the mip.
float2 lay = 4.0 * UV.y + float2(-1,1) * (UV.x * 6.0);
float2 thread = UV.y * 48.0 + float2(-1,1) * (UV.x * 36.0);
float layK = 0.0, fineK = 0.0;
#if !RAYHITGROUPSHADER && !defined(LUMEN_CARD_CAPTURE)
float2 fwLay = fwidth(lay), fwThread = fwidth(thread);
layK = 1.0-smoothstep(.23,.78,max(fwLay.x,fwLay.y));
fineK = 1.0-smoothstep(.22,.64,max(fwThread.x,fwThread.y));
#endif
float2 crossing = sin(3.14159265*lay);
float over = smoothstep(-.31,.31,crossing.x*crossing.y);
float2 weight = float2(over,1.0-over);
float ridge = dot(weight,abs(crossing));
float filament = dot(weight,sin(6.2831853*thread));
float2 slope = weight*sin(6.2831853*lay);
float2 tilt = float2(.85*(slope.y-slope.x),.53*(slope.x+slope.y));
float sheen = pow(1.0-saturate(abs(dot(normalize(N),normalize(V)))),3.0);
// Loose fibres bridge the valleys of a worn cover and catch light at grazing angles.
float wear = sqrt(fuzz);
c *= (1.0-.58*cavity*(1.0-.45*fuzz)) * (1.0+layK*(ridge-.64)*.46+fineK*.085*filament);
c += sheen * (.014 + .19*c) * (Age < 0.0 ? 1.0 + .4*Fade : .6 + 1.8*fuzz);
c = lerp(c, float3(.30,.295,.28), .15*wear*saturate(2.0*dot(c,float3(.2126,.7152,.0722))));
float dryRough = Age < 0.0 ? .63 : .50+.30*wear;
Rough = clamp(dryRough+.22*cavity+.12*layK*(.64-ridge)-.04*fineK*filament,.45,.92);
NormalOut = normalize(float3((.85*NM.xy-.31*layK*tilt)*(1.0-.4*fuzz),max(.48,NM.z)));
