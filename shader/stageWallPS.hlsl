#include "shadowCommon.hlsl"

Texture2D g_Texture : register(t0);
SamplerState g_SamplerState : register(s0);

float4 main(in ShadowPixel input) : SV_Target
{
    // Retain the rock's facet shading around the existing wall color.
    const float sampleGreen = g_Texture.Sample(g_SamplerState, input.TexCoord).g;
    const float shade = 1.0 + 3.0 * (sampleGreen - 112.0 / 255.0);
    return float4(shadowedColor(input) * shade, input.Diffuse.a);
}
