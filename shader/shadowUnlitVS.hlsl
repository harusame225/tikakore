#include "shadowCommon.hlsl"

ShadowPixel main(VS_IN input)
{
    ShadowPixel output;
    const float4 worldPosition = mul(input.Position, World);
    output.Position = mul(mul(worldPosition, View), Projection);
    output.LightPosition = mul(worldPosition, LightViewProjection);
    output.Diffuse = input.Diffuse * Material.Diffuse;
    output.Ambient = 0.0;
    output.TexCoord = input.TexCoord;
    return output;
}
