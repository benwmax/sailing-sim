// Bluewater glazing adapted to existing panes with no edge UVs. Project in
// centimetres in the boat's frame, so a bead stays put as the boat rolls.
float glassNear = 1.0 - smoothstep(130.0, 680.0, Depth);
float2 glassPos = .01 * acP;
float glassWave = sin(dot(glassPos, float2(13.2,4.7)) + .44*sin(20.3*glassPos.y));
float glassSweep = sin(dot(glassPos, float2(-4.7,23.4)) + glassWave);
float glassSmear = (glassWave*.4 + glassSweep*.6)*glassNear;
float2 glassBend = float2(glassWave,glassSweep)*.0019;
[branch] if (glassNear > 0.0)
{
    float2 q = glassPos * 54.0;
    float2 cell = floor(q);
    float3 h = frac(cell.xyx * float3(.1031,.1030,.0973));
    h += dot(h,h.yzx + 33.33);
    h = frac((h.xxy+h.yzz)*h.zyx);
    float2 uv = frac(q)-.5 + (h.xy-.5)*.5;
    float d = length(uv);
    float radius = .074+.12*h.y;
    float speck = (1.0-smoothstep(.012,.061,abs(d-radius))) * smoothstep(.88,.97,h.z) * glassNear;
    float bead = smoothstep(.95-.71*saturate(Rain),1.0,h.z)*(1.0-smoothstep(.55,1.0,d/radius));
    bead *= saturate(Rain*4.0)*glassNear;
    glassBend += uv*(bead/radius)*.34;
    rough = saturate(rough + .018*glassSmear + .054*speck - .024*bead);
    col += .009*speck;
    acHaze = saturate(acHaze + .016*speck + .055*bead);
}
