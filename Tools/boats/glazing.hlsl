// UV1.v = 2 + class, or 1 - that after the FBX flip. Untagged faces in a
// combined glass mesh are clear interior glass (tumblers, shower screen).
float code = round(abs(Pack.y-.5)-1.5);
float kind = ClassOverride < -.5 ? code : ClassOverride;
float screen = 1.0-step(.5,abs(kind));
float cabin = 1.0-step(.5,abs(kind-1.0));
float hull = 1.0-step(.5,abs(kind-2.0));
float roof = 1.0-step(.5,abs(kind-3.0));
float outside = screen + cabin + hull + roof;
float authored = (1.0-step(-.5,ClassOverride))*outside;
float3 tint = lerp(float3(.043,.064,.061),ScreenTint.rgb,screen);
tint = lerp(lerp(lerp(tint,CabinTint.rgb,cabin),HullTint.rgb,hull),RoofTint.rgb,roof);
float opacity = .18*(1.0-outside) + screen*ScreenDensity + cabin*CabinDensity + hull*HullDensity + roof*RoofDensity;

// Absorption through one sheet, with the ray bent inside the material
// (n=1.5). The forward renderer supplies the reflected environment and
// direct highlights. Fade the background as the view grazes the pane.
float cosine = saturate(abs(dot(normalize(N),normalize(V))));
float pathScale = rsqrt(.55556 + .44444*cosine*cosine);
float grazing = pow(1.0-cosine,5.0);
float transmission = pow(max(.01,1.0-opacity), pathScale) * (1.0-.90*grazing);
float closeRange = 1.0-smoothstep(130.0,680.0,Depth);
float2 edgeUV = abs(UV-.5)*2.0;
float lip = authored*smoothstep(.89,.996,max(edgeUV.x,edgeUV.y));
float2 p = UV * float2(1.35,.71);
float wave = sin(dot(p,float2(13.2,4.7)) + .44*sin(20.3*p.y));
float sweep = sin(dot(p,float2(-4.7,23.4)) + wave);
float smear = (wave*.4 + sweep*.6)*closeRange*authored;
float2 bend = (float2(wave,sweep)*.0019 + float2(sweep,-wave)*.0004)*authored;
float speck = 0.0;
float bead = 0.0;
[branch] if (closeRange*outside > 0.0)
{
    // Broken evaporation rings, strongest in the sheltered strip next to the seal.
    // Use the pane's own coordinates so the pattern stays put on the rolling boat.
    float2 q = p*54.0;
    float2 cell = floor(q);
    float3 h = frac(cell.xyx * float3(.1031,.1030,.0973));
    h += dot(h,h.yzx + 33.33);
    h = frac((h.xxy+h.yzz)*h.zyx);
    float2 uv = frac(q)-.5 + (h.xy-.5)*.5;
    float d = length(uv);
    float radius = .074+.12*h.y;
    speck = (1.0-smoothstep(.012,.061,abs(d-radius))) * smoothstep(.88,.97,h.z)
          * (.24+.76*lip) * closeRange;
    bead = smoothstep(.95-.71*saturate(Rain),1.0,h.z)*(1.0-smoothstep(.55,1.0,d/radius));
    bead *= saturate(Rain*4.0)*closeRange;
    bend += uv*(bead/radius)*.34;
}
float dirt = saturate(.38*lip + .025*smear + .22*speck);
RoughOut = clamp(Finish + .038*roof + .018*cabin + .018*smear + .28*dirt - .034*bead,.028,.34);
OpacityOut = saturate(1.0-transmission*(1.0-.24*lip-.062*speck-.055*bead));
NormalOut = normalize(float3(bend,1.0));
return tint*(1.0-.24*lip) + .036*speck;
