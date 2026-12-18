// Water is drawn after Lumen's screen traces. For the existing downward-view
// correction, approximate the slope at the reflected ray's water-plane hit.
// Vary the returning sky fraction only. Keep the trace cutoff on the smooth
// hull normal to avoid uncovering the submerged mesh on a passing ripple.
float waterCos = saturate(-waterRay.z);
#if !RAYHITGROUPSHADER && !defined(LUMEN_CARD_CAPTURE)
[branch] if (waterSkin > 0.0 && waterCos > .055 && waterCos < .72 && Depth < 2200.0)
{
    float heightM = (WP.z - WaterZ) * .01;
    float reach = clamp(heightM / waterCos, 0.0, 15.0);
    float2 hit = .01 * WP.xy + reach * waterRay.xy;
    // Fixed map directions keep the pattern stable when gusts turn the wind.
    // Dispersion for three short gravity waves, omega = sqrt(g * |k|).
    float3 phase = hit.x * float3(6.3, -4.1, 14.7) + hit.y * float3(2.8, 9.6, 7.1);
    float3 slopes = sin(phase - Time * float3(8.22, 10.12, 12.65));
    float2 tilt = float2(dot(slopes, float3(.058,-.016,.025)), dot(slopes, float3(.026,.038,.012)));
    float footprint = 1.0 - smoothstep(6.0, 15.0, reach);
    float gain = waterSkin * footprint * smoothstep(0.0,.18,heightM) * (1.0 - smoothstep(1.9,2.8,heightM))
               * smoothstep(.055,.16,waterCos) * (1.0 - smoothstep(.4,.72,waterCos))
               * smoothstep(.45,6.0,SeaWind.z) * (1.0 - smoothstep(950.0,2200.0,Depth));
    waterCos = saturate(waterCos - gain * dot(tilt, waterRay.xy));
}
#endif
float fw = 0.02 + 0.98 * pow(1.0 - waterCos, 5.0);
