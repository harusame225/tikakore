#define main surfaceColor
#include "vertexLightingPS.hlsl"
#undef main
#include "spotSurface.hlsli"

float4 main(PS_IN input, float3 world : TEXCOORD1, float3 normal : TEXCOORD2,
    float3 albedo : COLOR1) : SV_Target
{
    input.Diffuse.rgb += albedo * receivedSpotLight(world, normal);
    return surfaceColor(input);
}
