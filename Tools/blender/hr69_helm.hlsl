// UV1 selects the finish. UV0 is in metres, except for the instrument atlas.
// Telemetry = heading in degrees, SOG in knots, AWS in knots, signed AWA in degrees.
int slot = clamp((int)round(PackUV.x),0,7);
float4 palette[8] = {Varnish, SoleTeak, Canvas, Welt, Lamp, Acrylic, Plotter, Legend};
float3 colour = palette[slot].rgb;
Rough = palette[slot].a;
NormalOut = float3(0,0,1);
Fuzz = 0;
// Anti-reflection coating on the displays under the open sky and studio lights.
F0Out = slot==6 ? float3(.007,.008,.009) : float3(.04,.04,.04);
Glow = 0;
float2 uv = SurfaceUV.xy;
float2 footprint = fwidth(uv);
if (slot<=1)
{
    // The sole is laid on 79 mm centres. Offset the cut at each real
    // caulking joint, keeping the varnished leaves continuous.
    bool sole = slot==1 && LP.z<164.0;
    float board = sole ? floor(LP.y/7.9) : 0.0f;
    bool crosspiece = sole && ((LP.x>-562.7 && LP.x<-555.8) || LP.x < -648.2 || LP.x > -316.4);
    if (crosspiece)
    {
        board = floor(LP.x/20.0);
        uv = uv.yx;
    }
    // Two small service lids beside the coamings have their own 81 mm seams.
    if (slot==1 && abs(LP.x+294.4)<12.7 && abs(abs(LP.y)-101.8)<42.1 && LP.z>230.)
        board = floor((abs(LP.y)-101.8)/8.1) + 11.0;
    float3 cut = frac((board+3.0)*float3(.618034,.414214,.754878));
    cut = frac((cut+cut.yzx)*(cut.zxy+17.31));
    float2 woodUV = uv/float2(1.6,.48);
    woodUV.x *= .88+.27*cut.y;
    woodUV.y += .006*sin(2.3*uv.x+cut.z*13.)+.002*sin(7.4*uv.x+board);
    float3 timber = Texture2DSample(Wood,WoodSampler,woodUV+cut.yz).rgb;
    float figure = timber.r-.50;
    float tone = slot==1 ? cut.x-.5 : 0.0f;
    colour *= 1 + tone*float3(.22,.27,.34) + figure*float3(.78,.89,1.05) - .16*timber.g;
    float relief = slot==0 ? .053f : .26f;
    NormalOut = normalize(float3(.004*figure,relief*(timber.b-.5),1));
    if (crosspiece) NormalOut.xy = NormalOut.yx;
    Rough = saturate(Rough + .061*tone + .14*timber.g - .11*figure);
    // Rain soaks the exposed sole and lies on top of the clear varnish.
    float damp = saturate(DeckWet);
    colour *= lerp(float3(1,1,1),slot==0 ? float3(.98,.96,.95) : float3(.72,.63,.55),damp);
    Rough = lerp(Rough,slot==0 ? .14f : .26f,damp);
}
else if (slot==2 || slot==3)
{
    // Compact outdoor acrylic with a bound edge and a rain-resistant face.
    float damp=saturate(DeckWet);
    float softness=slot==2 ? .11f : .065f;
    float tileSize=.049;
    float clothWidth=0.;
    #include "upholstery.hlsl"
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
