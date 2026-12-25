// Shared fleet upholstery. UV0 is a metre-scale cut pattern, Pack V identifies
// the panel (see upholstery.py). No dependence on boat position or orientation.
// The parent supplies ClothN, ClothM, the palette and wetness for this panel.
int panel = (int)floor(abs(PackUV.y-.5)+.01);
bool boxing = panel==2;
bool wool = panel==3;
bool pillow = panel==4;
float fleck = wool ? 1.0f : pillow ? .74f : .0f;
float fuzz = lerp(softness,.52,fleck);
float widthM = max(footprint.x,footprint.y);
float2 clothUV = uv / (boxing ? .045f : lerp(tileSize,.096,fleck));
// All the maps are periodic and mipmapped. The normals are BC5, sampled
// directly from a texture object in this custom node.
float3 yarn = Texture2DSample(ClothM,ClothMSampler,clothUV).rgb;
float2 relief = Texture2DSample(ClothN,ClothNSampler,clothUV).rg*2.-1.;
float fineFade = 1.-smoothstep(.001,.0038,widthM);
// Irregular dyed yarn and slubs. The coarser mottling survives the transition
// from the individual strands to a soft surface at a standing distance.
float2 field = uv * float2(2.91,3.37);
float heather = Texture2DSample(ClothM,ClothMSampler,field+.29).b-.5;
float variation = heather*(.36+.61*fuzz+.19*fleck);
float light = (yarn.r-.5)*.91 - (yarn.g-.125)*.47;
float yarnMix = .57+fuzz+.24*fleck;
float mottling = boxing ? 0.0f : variation*yarnMix;
colour *= max(.40,1.+mottling + fineFade*yarnMix*light);
float2 tilt = relief*(.31+.35*fuzz)*fineFade;
Rough += (.14*yarn.g-.021)*fineFade + .06*mottling;
if (boxing)
{
    // The real welt sits at V=0. A compressed channel beside it carries
    // lockstitches on a 4.5 mm pitch. Retain the crease after the yarn mips out.
    float side = uv.y;
    float row = side-.0075;
    float stitch = frac(uv.x/.0045)-.5;
    float pitchFade = 1.-smoothstep(.0013,.0038,footprint.x);
    float spread = .00063 + min(footprint.y*.42,.0028);
    float bump = exp2(-row*row/(spread*spread));
    float stitchBody = 1.-smoothstep(.24,.43,abs(stitch));
    float hole = exp2(-18.*pow(.5-abs(stitch),2.)) * bump;
    float thread = bump*stitchBody*pitchFade*.00063/spread;
    float trench = exp2(-row*row/.000004);
    float tuck = exp2(-abs(side)*275.);
    float ripple = sin(6.283185*stitch)*pitchFade;
    colour *= 1.-.42*tuck-.15*trench-.34*hole*pitchFade;
    colour = lerp(colour, min(1.,colour*1.37+.105),thread);
    tilt.y += .17*trench*row/.002 - .36*thread*row/spread + .11*tuck*sign(side);
    tilt.x += .075*trench*ripple;
    Rough -= thread*.18;
}
if (wool)
{
    // Woven border and fine cross yarns carried over the fold, with a
    // softer ridge of stitching beside the selvedge.
    float edge = min(uv.x,abs(clothWidth-uv.x));
    float hem = exp2(-abs(edge-.006)*540.);
    float check = smoothstep(.37,.48,abs(frac(uv.x*65.)-.5)) +
                  smoothstep(.38,.49,abs(frac(uv.y*62.)-.5));
    colour *= 1.-.17*hem-.125*check*(1.-smoothstep(.002,.009,widthM));
    tilt.y += .064*hem;
}
Fuzz = fuzz*(1.-.61*damp);
colour *= 1.-.16*damp;
Rough = lerp(clamp(Rough,.49,.96),.48,damp);
NormalOut = normalize(float3(tilt,1.));
