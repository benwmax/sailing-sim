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
float2 uv=SurfaceUV.xy;
float2 footprint=fwidth(uv);
float fine=saturate(1-max(footprint.x,footprint.y)*385);
float micro=noise2.sample2(uv*720)*fine;
if (slot<2)
{
    // Quarter-sawn panels, with broad changes of figure and open pores.
    float warp=noise2.sample2(uv*float2(1.4,4.0));
    float2 grain=uv+float2(0,.013*warp+.001*sin(23*uv.x+4*uv.y));
    float ribbon=noise2.sample2(grain*float2(2,27));
    float late=noise2.sample2(grain*float2(4.5,149))*saturate(1-footprint.y*95);
    float pores=noise2.sample2(grain*float2(26,640))*saturate(1-footprint.y*390);
    float detail=.14*ribbon+.15*late+.25*pores+.07*micro;
    colour*=1+detail;
    Rough+=.13*pores+.07*late;
    NormalOut=normalize(float3(.023*micro,.10*pores+.026*late,1));
}
else if (slot<=4)
{
    float2 threads=sin(uv*2740);
    float slub=noise2.sample2(uv*64);
    float weave=dot(threads,float2(.6,.4))*fine;
    colour*=1+.15*weave+.36*micro+.11*slub;
    NormalOut=normalize(float3(.16*threads*fine+.08*micro,1));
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
Glow+=colour*float3(1,.81,.51)*wash;
return colour;
