#include "common.hlsl"

Texture2D g_Texture : register(t0);
Texture2D<float> g_SealedFloor : register(t1);
SamplerState g_SamplerState : register(s0);

cbuffer FloorMaskBuffer : register(b7)
{
    float2 floorMaskScale;
    uint2 floorMaskSize;
};

float4 main(in PS_IN input) : SV_Target
{
    if (floorMaskSize.x > 1 && floorMaskSize.y > 1)
    {
        const int2 cell = clamp(int2(input.TexCoord * floorMaskScale), int2(0, 0), int2(floorMaskSize) - 1);
        if (g_SealedFloor.Load(int3(cell, 0)) > 0.5) return float4(0.0, 0.0, 0.0, 1.0);
    }

    // One 40-world-unit tile, shared by the base floor, raised floors and title.
    float3 texel = g_Texture.Sample(g_SamplerState, input.TexCoord / 4.0).rgb;
    // Blend toward warm beige before lighting, keeping the stone pattern visible.
    const float FLOOR_LIGHTEN_AMOUNT = 0.18;
    float3 paleBrown = lerp(texel, float3(0.95, 0.86, 0.74), FLOOR_LIGHTEN_AMOUNT);
    return float4(paleBrown * input.Diffuse.rgb, input.Diffuse.a);
}
