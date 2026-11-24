#include "shadowCommon.hlsl"

Texture2D g_Texture : register(t0);
Texture2D<float> g_SealedFloor : register(t1);
SamplerState g_SamplerState : register(s0);

cbuffer FloorMaskBuffer : register(b7)
{
    float2 floorMaskScale;
    uint2 floorMaskSize;
};

float4 main(in ShadowPixel input) : SV_Target
{
    if (floorMaskSize.x > 1 && floorMaskSize.y > 1)
    {
        const int2 cell = clamp(int2(input.TexCoord * floorMaskScale), int2(0, 0), int2(floorMaskSize) - 1);
        if (g_SealedFloor.Load(int3(cell, 0)) > 0.5) return float4(0.0, 0.0, 0.0, 1.0);
    }

    // Mirror every four field cells so adjacent repetitions have matching edges.
    const float2 mirrored = 1.0 - abs(2.0 * frac(input.TexCoord / 8.0) - 1.0);
    // Sample the top-left 128px square of the original 512px atlas, inset from its edges.
    const float2 atlasUV = (2.5 + mirrored * 123.0) / 512.0;
    const float3 texel = g_Texture.Sample(g_SamplerState, atlasUV).rgb;
    const float luma = dot(texel, float3(0.2126, 0.7152, 0.0722));
    // Expand the dirt swatch's narrow luminance range without making the floor busy.
    const float dirtDetail = saturate((luma - 0.45) / 0.13);
    const float3 lighting = shadowedColor(input);
    const float lightness = max(lighting.r, max(lighting.g, lighting.b));
    const float shade = lerp(0.71, 0.83, dirtDetail) * lightness;
    return float4(shade, shade, shade, input.Diffuse.a);
}
