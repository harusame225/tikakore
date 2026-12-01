#include "common.hlsl"

Texture2D g_Texture : register(t0);
SamplerState g_SamplerState : register(s0);

float oldFloorPattern(float2 coordinate)
{
    // The previous floor's gray dirt swatch, repeated at its original world scale.
    float2 mirrored = 1.0 - abs(2.0 * frac(coordinate / 80.0) - 1.0);
    float3 texel = g_Texture.Sample(g_SamplerState, (2.5 + mirrored * 123.0) / 512.0).rgb;
    float luma = dot(texel, float3(0.2126, 0.7152, 0.0722));
    return lerp(0.71, 0.83, saturate((luma - 0.45) / 0.13));
}

float4 main(PS_IN input, float3 world : TEXCOORD1, float3 normal : TEXCOORD2) : SV_Target
{
    float3 blend = pow(abs(normalize(normal)), 4.0);
    blend /= max(dot(blend, 1.0), 0.0001);
    float detail = dot(blend, float3(oldFloorPattern(world.zy),
        oldFloorPattern(world.xz), oldFloorPattern(world.xy)));
    // Preserve the fixed/breakable wall tint and contact highlighting.
    return float4(input.Diffuse.rgb * (detail / 0.77), input.Diffuse.a);
}
