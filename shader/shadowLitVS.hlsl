#include "shadowCommon.hlsl"

ShadowPixel main(VS_IN input)
{
    ShadowPixel output;
    const float4 worldPosition = mul(input.Position, World);
    const float3x3 normalMatrix = transpose(Inverse3x3((float3x3)World));
    const float3 normal = mul(input.Normal.xyz, normalMatrix);
    const float3 worldNormal = normal * rsqrt(max(dot(normal, normal), 1e-12));
    const float diffuse = saturate(-dot(Light.Direction.xyz, worldNormal));
    output.Diffuse = float4(input.Diffuse.rgb * Material.Diffuse.rgb * diffuse * Light.Diffuse.rgb,
        input.Diffuse.a * Material.Diffuse.a);
    output.Ambient = input.Diffuse.rgb * Material.Ambient.rgb * Light.Ambient.rgb + Material.Emission.rgb;
    output.Position = mul(mul(worldPosition, View), Projection);
    output.LightPosition = mul(worldPosition, LightViewProjection);
    output.TexCoord = input.TexCoord;
    return output;
}
