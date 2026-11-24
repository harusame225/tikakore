#include "shadowCommon.hlsl"

ShadowPixel main(VS_IN input)
{
    ShadowPixel output;
    const float4 worldPosition = mul(input.Position, World);
    const float3x3 normalMatrix = transpose(Inverse3x3((float3x3)World));
    output.WorldNormal = normalize(mul(input.Normal.xyz, normalMatrix));
    const float diffuse = saturate(-dot(Light.Direction.xyz, output.WorldNormal));
    output.Diffuse = float4(input.Diffuse.rgb * Material.Diffuse.rgb * diffuse * Light.Diffuse.rgb,
        input.Diffuse.a * Material.Diffuse.a);
    output.Ambient = input.Diffuse.rgb * Material.Ambient.rgb * Light.Ambient.rgb + Material.Emission.rgb;
    output.Position = mul(mul(worldPosition, View), Projection);
    output.LightPosition = mul(worldPosition, LightViewProjection);
    output.TexCoord = input.TexCoord;
    return output;
}
