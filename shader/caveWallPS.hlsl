#include "common.hlsl"

Texture2D g_Texture : register(t0);
SamplerState g_SamplerState : register(s0);

float4 main(in PS_IN input) : SV_Target
{
    const float3 luminance = float3(0.2126f, 0.7152f, 0.0722f);
    const float4 texel = g_Texture.Sample(g_SamplerState, input.TexCoord);
    const float light = saturate(dot(input.Diffuse.rgb, luminance));
    // 直接光が当たらない岩肌にも、灰色の凹凸を残す。
    const float gray = dot(texel.rgb, luminance) * (0.52f + 0.48f * light);
    return float4(gray, gray, gray, texel.a * input.Diffuse.a);
}
