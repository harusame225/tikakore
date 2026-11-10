#include "common.hlsl"

Texture2D g_Texture : register(t0);
SamplerState g_SamplerState : register(s0);

float4 main(in PS_IN input) : SV_Target
{
    // Mirror every four field cells so adjacent repetitions have matching edges.
    const float2 mirrored = 1.0 - abs(2.0 * frac(input.TexCoord / 8.0) - 1.0);
    // Sample the top-left 128px square of the original 512px atlas, inset from its edges.
    const float2 atlasUV = (2.5 + mirrored * 123.0) / 512.0;
    const float3 texel = g_Texture.Sample(g_SamplerState, atlasUV).rgb;
    const float luma = dot(texel, float3(0.2126, 0.7152, 0.0722));
    // Expand the dirt swatch's narrow luminance range without making the floor busy.
    const float dirtDetail = saturate((luma - 0.45) / 0.13);
    const float lightness = max(input.Diffuse.r, max(input.Diffuse.g, input.Diffuse.b));
    const float shade = lerp(0.71, 0.83, dirtDetail) * lightness;
    return float4(shade, shade, shade, input.Diffuse.a);
}
