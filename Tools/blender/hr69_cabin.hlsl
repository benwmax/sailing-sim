// One draw for pale oak, end trim, fabric, lacquer and recessed lighting.
// UV0 is in metres on the dominant face. UV1.x selects the finish. The
// footprint attenuates individual fibres before they alias as the boat rolls.
struct FibreNoise
{
    float hash(float2 p)
    {
        float3 h = frac(float3(p.xyx) * float3(.1031,.1030,.0973));
        h += dot(h,h.yzx+33.33);
        return frac((h.x+h.y)*h.z);
    }
    float sample2(float2 p)
    {
        float2 a=floor(p), t=frac(p);
        t=t*t*(3-2*t);
        return lerp(lerp(hash(a),hash(a+float2(1,0)),t.x),
                    lerp(hash(a+float2(0,1)),hash(a+1),t.x),t.y)-.5;
    }
};
FibreNoise noise2;
int slot = clamp((int)round(PackUV.x),0,7);
float4 palette[8]={Oak, Edge, Slate, Linen, Marine, Porcelain, Instrument, Light};
float4 p=palette[slot];
float3 colour=p.rgb;
Rough=p.a;
Glow=0;
NormalOut=float3(0,0,1);
Fuzz=0;
float2 uv=SurfaceUV.xy;
float2 footprint=fwidth(uv);
float fine=saturate(1-max(footprint.x,footprint.y)*385);
float micro=noise2.sample2(uv*720)*fine;
if (slot<2)
{
    // Matched horizontal quarter-cut veneer across a bank of lockers. The
    // narrow door posts run upright, and the framing is cut from a second leaf.
    float3 local = LP * .01;
    float2 sheet = uv;
    bool upright = local.z > -.08 && local.z < 1.66 &&
        ((min(abs(local.x-1.42),abs(local.x-2.21)) < .038 &&
          min(abs(local.y+.595),abs(local.y-.245)) < .056) ||
         (abs(local.x-3.137)<.053 && min(abs(abs(local.y+1.11)-.321),abs(abs(local.y-.789)-.321))<.036));
    if (upright) sheet = sheet.yx;
    if (slot==1) sheet += float2(.631,.193);
    // Subtle longitudinal wander. The mask carries both the long figure
    // and much finer vessels, so the pores disappear naturally in the mips.
    sheet.y += .004*noise2.sample2(sheet*float2(1.25,4.0));
    float3 oak = Texture2DSample(Wood,WoodSampler,sheet/float2(1.6,.48)).rgb;
    float broad = noise2.sample2(sheet * float2(.83,10.2));
    float figure = oak.r-.5;
    float pore = oak.g;
    colour *= 1 + .155*broad + figure*float3(.79,.96,1.16) - .17*pore;
    // Satin clear finish fills most of the pores. Leave the grazing
    // reflection smooth across the veneer and brighter on rounded lippings.
    Rough = clamp(Rough + .166*pore - .101*figure + .034*broad, .24, .57);
    float2 slope = float2(.006*micro,.079*(oak.b-.5));
    NormalOut = normalize(float3(upright ? slope.yx : slope,1));
}
else if (slot==2 || (slot<=4 && abs(PackUV.y-.5)>.75))
{
    // Blue wool blend, cream linen and the navy plaid. The smooth lining
    // and book covers share palette entries, but have no cut-panel tag.
    float damp=0.;
    float softness=slot==2 ? .34f : .21f;
    float tileSize=slot==2 ? .071f : .054f;
    float clothWidth=slot==4 ? .466f : .472f;
    #include "upholstery.hlsl"
}
else if (slot==7) Glow=colour*3.5;
// Soft spill on the oak and sole local to the recessed strip lighting.
// LP stays in the frame of the yacht as the hull moves and heels.
float3 q=LP*.01;
// Decorative chart at the port desk. Chart symbols are in screen metres.
// The engine paint also uses Instrument, so isolate the screen by position.
if (slot==6 && q.y < -2)
{
    float2 pt=q.xz-float2(-2.145,.94);
    float2 dc=pt*float2(1.0,1.14);
    float shore=abs(dc.x+.095*sin(10*dc.y))-.247+noise2.sample2(dc*11)*.078
                +noise2.sample2(dc*43)*.021;
    float3 sea=lerp(float3(.026,.098,.17), float3(.052,.34,.41),step(-.077,shore));
    sea=lerp(sea,float3(.26,.62,.61),step(-.028,shore));
    sea=lerp(sea,float3(.88,.67,.31),smoothstep(-.002,.002,shore));
    float2 grid=abs(frac(pt*10+.5)-.5);
    sea*=1-.24*(1-smoothstep(.0,.02,min(grid.x,grid.y)));
    float2 d=pt-float2(.03,-.042);
    float rings=abs(frac(length(d)*10+.5)-.5);
    sea=lerp(sea,.86, .39*(1-smoothstep(.003,.019,rings)));
    float route=abs(d.x+.38*d.y+.53*max(0,d.y-.092));
    sea=lerp(sea,float3(1,.18,.38),1-smoothstep(.001,.003,route));
    float mark=abs(d.x+.43*d.y)-.007+.45*d.y;
    if (mark<0 && abs(d.y)<.014) sea=1;
    if (abs(pt.y)>.178 || pt.x>.34)
    {
        sea=float3(.011,.026,.057);
        if (pt.x>.35 && abs(pt.y)<.175 && abs(frac(pt.y*12+.5)-.5)<.18)
            sea=lerp(sea,float3(.42,.79,.83),1-smoothstep(.008,.011,abs(pt.x-.368)));
        if (abs(pt.y)>.184 && abs(pt.x)<.325 && frac(pt.x*10)>.24)
            sea=lerp(sea,float3(.4,.73,.8),step(abs(abs(pt.y)-.19),.003));
    }
    Glow=sea*.65;
    colour=sea*.48;
}
// Smoked portholes on the two laundry machines. A dark annular gasket
// separates each curved window from the stainless drum behind it.
if (slot==6 && q.x < -4.11 && q.x > -4.56 && q.y < -1.62 && q.y > -1.86)
{
    float2 v=(q.xz-float2(-4.331,q.z>.73?1.153:.261))/.155;
    float r=length(v);
    float3 drum=lerp(float3(.103,.165,.23),float3(.42,.49,.55),
                     saturate(.42+.32*sin(8*v.y+3*v.x)+.16*sin(r*36)));
    float2 dots=abs(frac(v*13)-.5);
    drum*=1-.52*(1-smoothstep(.079,.18,length(dots)));
    float arc=smoothstep(.59,.68,r)*(1-smoothstep(.68,.83,r));
    colour=lerp(drum,float3(.024,.042,.071),smoothstep(.62,.94,r));
    colour+=arc*.18+.11*smoothstep(.45,.48,v.y-v.x*.35);
    Rough=.12;
    Glow=.13*colour;
}
// Quiet seascape on the recessed screen opposite the owner's berth.
if (slot==6 && q.x< -5.99)
{
    float2 t=q.yz-float2(.065,1.119);
    float sky=smoothstep(-.06,.32,t.y);
    float3 scene=lerp(float3(.89,.55,.33),float3(.12,.23,.40),sky);
    float hills=noise2.sample2(t*float2(7,2))*.092+.029*cos(6*t.x);
    scene=lerp(float3(.08,.15,.205),scene,smoothstep(hills,hills+.004,t.y));
    float ripples=noise2.sample2(t*float2(11,191));
    if(t.y<-.076)
        scene=lerp(float3(.062,.16,.218),float3(.425,.565,.584),
                   saturate(.96+t.y*2.2+ripples*.32));
    Glow=scene*.34;
    colour=scene*.48;
}
float u=abs(q.y);
float under=abs(q.z+.09);
float wash=0;
if (q.x> -1.8 && q.x<.82)
{
    float outer=q.y>0?1.66:1.32;
    wash+=.32*exp2(-12*(abs(u-outer)+under));
}
if (q.x> -4.26 && q.x< -2.65 && q.y>.7)
    wash+=.34*exp2(-12*(min(abs(u-1.17),abs(u-1.92))+under));
if (q.x< -6.5) wash+=.23*exp2(-12*(abs(u-.85)+under));
if (q.x<2.9) wash+=.25*exp2(-7*(abs(u-2.34)+abs(q.z-1.29)));
if (q.x> .91 && q.x<6.61)
{
    float edge=q.x>4.1?.68:(q.y>0?1.24:1.44);
    wash+=.41*exp2(-12*(abs(u-edge)+under));
    if (q.x>4.18)
        wash+=.20*exp2(-8*(abs(q.x-6.45)+abs(q.z-1.39)));
}
if (q.x> -5.90 && q.x< -3.09 && u<.66)
    wash+=.13*exp2(-1.9*(abs(q.z-1.48)+abs(q.y-.29)));
if (q.x> -1.18 && q.x<.44 && q.y< -1.35)
    wash+=.65*exp2(-11*(abs(q.x+.38)+abs(q.z-.86)+abs(q.y+1.69)));
Glow+=colour*float3(1,.86,.64)*wash;
return colour;
