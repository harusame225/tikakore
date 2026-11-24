#include "shadowCommon.hlsl"
#include "caveFloorCommon.hlsli"

float4 main(ShadowPixel input) : SV_Target
{
    // Keep the authored floor brightness in direct light, and retain the scene ambient in shade.
    const float3 ambientFloor = min(input.Diffuse.rgb, Light.Ambient.rgb);
    const float3 lighting = input.Ambient + lerp(ambientFloor, input.Diffuse.rgb, shadowVisibility(input));
    return shadeCaveFloor(input.TexCoord, float4(lighting, input.Diffuse.a));
}
