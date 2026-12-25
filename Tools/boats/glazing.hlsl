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
// Retain the wet surface from the aft seats, about four metres away.
float closeRange = 1.0-smoothstep(130.0+220.0*screen,680.0+135.0*screen,Depth);
// Only a pantograph pane carries metre coordinates in the reserved U range.
// Reconstruct the original tapered pane UV for the edge seal and finish.
float2 paneUV = UV;
float wiped = 0.0;
[branch] if (authored*screen > .5 && UV.x > 2.0)
{
    float2 cm = float2(UV.x-3.0,UV.y)*100.0;
    float v = cm.y/97.254;
    paneUV = float2(.5+.5*cm.x/lerp(78.0,71.0,v),v);
    [branch] if (Rain > 0.0 && closeRange > 0.0)
    {
        // The blade stays upright as the joint travels on its circular arc.
        float dx = abs(cm.x)-WipeArc.x;
        float joint = WipeArc.y-sqrt(max(0.0,WipeArc.z*WipeArc.z-dx*dx));
        float edge = max(abs(dx)-WipeSpan.x,abs(cm.y-joint)-WipeSpan.y);
        float s = saturate(.5+.5*dx/WipeSpan.x);
        wiped = (1.0-smoothstep(-.18,.18,edge))*Texture2DSampleLevel(WipeMap,WipeMapSampler,float2(s,.5),0).r;
    }
}
float2 edgeUV = abs(paneUV-.5)*2.0;
float lip = authored*smoothstep(.89,.996,max(edgeUV.x,edgeUV.y));
float2 p = paneUV * float2(1.35,.71);
float wave = sin(dot(p,float2(13.2,4.7)) + .44*sin(20.3*p.y));
float sweep = sin(dot(p,float2(-4.7,23.4)) + wave);
float smear = (wave*.4 + sweep*.6)*closeRange*authored;
float2 bend = (float2(wave,sweep)*.0019 + float2(sweep,-wave)*.0004)*authored;
float speck = 0.0;
float bead = 0.0;
float catchLight = 0.0;
float film = screen*closeRange*saturate(Rain*1.5)*(1.0-wiped);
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
    // Drops return individually after the pass. Shape the meniscus and
    // a small sky-facing highlight separately from the dry salt marks.
    float onset = .045 + .69*frac(h.x*7.317 + h.z*3.27);
    float wet = smoothstep(onset,onset+.18,1.0-wiped)*saturate(Rain*4.0)*closeRange;
    float lensScale = 1.0 + screen*(.27+.32*smoothstep(200.0,450.0,Depth));
    float2 drop = uv / min(.25,radius*lensScale);
    drop.y *= 1.0-.18*screen*h.y;
    float r = length(drop);
    bead = smoothstep(.92-.83*saturate(Rain),.98,h.z)*(1.0-smoothstep(.68,1.0,r))*wet;
    catchLight = screen*bead*(1.0-smoothstep(.08,.52,length(drop-float2(-.21,.39))));
    bend += drop*bead*(.34+.36*screen);
}
float dirt = saturate(.38*lip + .025*smear + .22*speck);
RoughOut = clamp(Finish + .038*roof + .018*cabin + .018*smear + .28*dirt + .034*film - .034*bead,.028,.34);
OpacityOut = saturate(1.0-transmission*(1.0-.24*lip-.062*speck-(.055+.56*screen)*bead-.075*film));
NormalOut = normalize(float3(bend,1.0));
return tint*(1.0-.24*lip) + .036*speck + .84*catchLight;
