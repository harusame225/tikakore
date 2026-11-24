#ifndef CAR_ESCAPE_SHADOW_COMMON
#define CAR_ESCAPE_SHADOW_COMMON
#include "common.hlsl"

cbuffer ShadowBuffer : register(b8)
{
    matrix LightViewProjection;
    float4 ShadowParameters; // inverse map size, filter radius, bias, strength
    float4 ShadowOptions;   // enabled, soft, padding
};
Texture2D<float> ShadowDepth : register(t2);
SamplerComparisonState ShadowSampler : register(s1);

struct ShadowPixel
{
    float4 Position : SV_POSITION;
    float4 Diffuse : COLOR0;
    float3 Ambient : COLOR1;
    float2 TexCoord : TEXCOORD0;
    float4 LightPosition : TEXCOORD1;
    float3 WorldNormal : TEXCOORD2;
};

float shadowVisibility(ShadowPixel input)
{
    if (ShadowOptions.x < 0.5 || input.LightPosition.w <= 0.0) return 1.0;
    const float3 projected = input.LightPosition.xyz / input.LightPosition.w;
    const float2 uv = projected.xy * float2(0.5, -0.5) + 0.5;
    if (any(uv < 0.0) || any(uv > 1.0) || projected.z <= 0.0 || projected.z >= 1.0) return 1.0;
    const float slope = 1.0 - abs(dot(normalize(input.WorldNormal), normalize(-Light.Direction.xyz)));
    const float depth = projected.z - ShadowParameters.z * (1.0 + 2.0 * slope);
    float visibility = 0.0;
    if (ShadowOptions.y < 0.5)
    {
        uint width, height;
        ShadowDepth.GetDimensions(width, height);
        const int2 pixel = clamp(int2(uv * float2(width, height)), int2(0, 0), int2(width, height) - 1);
        visibility = depth <= ShadowDepth.Load(int3(pixel, 0)) ? 1.0 : 0.0;
    }
    else
    {
        // 5x5 percentage-closer filtering. Each tap compares depth before filtering.
        [unroll] for (int y = -2; y <= 2; ++y)
            [unroll] for (int x = -2; x <= 2; ++x)
                visibility += ShadowDepth.SampleCmpLevelZero(ShadowSampler,
                    uv + float2(x, y) * ShadowParameters.x * ShadowParameters.y, depth);
        visibility /= 25.0;
    }
    return lerp(1.0, visibility, ShadowParameters.w);
}

float3 shadowedColor(ShadowPixel input)
{
    return input.Ambient + input.Diffuse.rgb * shadowVisibility(input);
}
#endif
