#define main vertexLighting
#include "vertexLightingVS.hlsl"
#undef main
#include "playerSpot.hlsli"

PS_IN main(VS_IN input)
{
    PS_IN output = vertexLighting(input);
    float4 world = mul(input.Position, World);
    float3 normal = normalize(mul(input.Normal.xyz, transpose(Inverse3x3((float3x3)World))));
    float direct = spotLighting(world.xyz, normal, mul(world, SpotViewProjection));
    output.Diffuse.rgb += input.Diffuse.rgb * Material.Diffuse.rgb * direct;
    return output;
}
