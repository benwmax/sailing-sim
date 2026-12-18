// UV1 selects the finish. UV0 is in metres, except for the instrument atlas.
// Telemetry = heading in degrees, SOG in knots, AWS in knots, signed AWA in degrees.
int slot = clamp((int)round(PackUV.x),0,7);
float4 palette[8] = {Varnish, SoleTeak, Canvas, Welt, Lamp, Acrylic, Plotter, Legend};
float3 colour = palette[slot].rgb;
Rough = palette[slot].a;
NormalOut = float3(0,0,1);
// Anti-reflection coating on the displays under the open sky and studio lights.
F0Out = slot==6 ? float3(.007,.008,.009) : float3(.04,.04,.04);
Glow = 0;
float2 uv = SurfaceUV.xy;
float2 footprint = fwidth(uv);
float fine = saturate(1-max(footprint.x,footprint.y)*350);
if (slot<=1)
{
    float along = uv.x;
    float across = uv.y+.004*sin(12*uv.y+3*along)+.0016*sin(52*uv.y+7*along);
    float figure = sin(126*across+2.1*sin(29*across+along));
    float ribbon = sin(497*across+3*figure)*saturate(1-footprint.y*130);
    float pore = sin(1647*across+5*ribbon)*fine;
    colour *= 1+.098*figure+.046*ribbon+.057*pore;
    NormalOut = normalize(float3(.004*ribbon,.018*pore+.006*figure,1));
    Rough += .028*ribbon;
}
else if (slot==2 || slot==3)
{
    float2 thread = sin(uv*3614)*fine;
    float rib = sin(uv.x*1273+sin(uv.y*806))*saturate(1-footprint.x*280);
    NormalOut = normalize(float3(.105*thread+.025*rib,1));
    colour *= 1+.054*thread.x*thread.y+.027*rib;
}
else if (slot==4) Glow = 2.8*colour;
else if (slot>=6)
{
    float2 size = float2(2048,1024);
    float2 p = uv*size;
    float2 dx = ddx(uv), dy = ddy(uv);
    colour = Texture2DSampleGrad(Faces,FacesSampler,uv,dx,dy).rgb;
    if (slot==6)
    {
        float2 centre = 0, extent = 1;
        float value = -1;
        bool decimal = false;
        float dial = 0;
        float2 origin = 0;
        if (p.x<1024 && p.y<608)
        {
            decimal = p.x>512;
            value = decimal ? Telemetry.y : Telemetry.x;
            centre = float2(decimal ? 885 : 139,531);
            extent = float2(251,113);
        }
        else if (p.x<1024)
        {
            int i = (int)floor(p.x/204);
            centre = float2(103+204*i,757);
            extent = float2(172,95);
            decimal = i<2;
            if (i<4) value = i==0 ? Telemetry.y : i==1 ? Telemetry.z : i==2 ? Telemetry.x : abs(Telemetry.w);
            else { origin = float2(919,754); dial = 53; }
        }
        else if (p.x<1536)
        {
            decimal = p.y<192;
            value = decimal ? Telemetry.z : abs(Telemetry.w);
            centre = float2(1451,decimal ? 144 : 282);
            extent = float2(152,79);
            origin = float2(1204,201);
            dial = 152;
        }
        if (dial>0)
        {
            float a = radians(Telemetry.w);
            float2 r = (p-origin)/dial;
            float f = dot(r,float2(sin(a),-cos(a)));
            float d = abs(dot(r,float2(cos(a),sin(a))));
            if (f>0 && f<1 && d<.034+.06*step(.78,f)) colour=float3(1,.16,.013);
        }
        float2 t = (p-centre)/extent+.5;
        if (value>=0 && all(t>=0) && all(t<1))
        {
            // Fixed-width degrees, compact decimal point for knots. Sample the glyph
            // with the original screen derivatives to avoid mip seams when numbers roll.
            float number = round(min(999.0,value*(decimal ? 10 : 1)));
            float cells = decimal ? 3.37 : 3;
            float x = t.x*cells;
            bool dotCell = decimal && x>=2 && x<2.37;
            x -= decimal && x>=2.37 ? .37 : 0;
            float digit = dotCell ? 10 : fmod(floor(number/pow(10.0,2-floor(x))),10);
            float2 glyph = float2(1074+88*digit+84*(dotCell ? x-2.185 : frac(x)-.5),922+142*(t.y-.5));
            float2 scale = float2(84*cells,142)/extent;
            float ink = Texture2DSampleGrad(Faces,FacesSampler,glyph/size,dx*scale,dy*scale).r;
            if (!decimal || number>=100 || x>=1)
                colour=lerp(colour,float3(.94,.99,1.0),saturate(ink*1.45));
        }
        // Keep the pale coastline legible in daylight and preserve the red
        // course line. The dark glass still reflects the sky above the cockpit.
        bool mapArea = p.x<1024 && p.y>=45 && p.y<600 && (p.y<413 || (p.x>278 && p.x<746));
        Glow = colour*(mapArea ? .61 : 1.12);
        colour *= mapArea ? .23 : .33;
    }
    else Glow = colour*.2;
}
return colour;
