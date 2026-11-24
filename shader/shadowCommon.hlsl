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
};

float shadowVisibility(ShadowPixel input)
{
    if (ShadowOptions.x < 0.5 || input.LightPosition.w <= 0.0) return 1.0;
    const float3 projected = input.LightPosition.xyz / input.LightPosition.w;
    const float2 uv = projected.xy * float2(0.5, -0.5) + 0.5;
    // Predict the receiver's depth at each shadow texel on the actual triangle.
    // A single reference depth makes neighboring taps shadow the same sloped rock face.
    const float3 uvDepth = float3(uv, projected.z);
    const float3 plane = cross(ddx(uvDepth), ddy(uvDepth));
    const float2 gradient = abs(plane.z) > 1e-12 ? -plane.xy / plane.z : 0.0;
    if (any(uv < 0.0) || any(uv > 1.0) || projected.z <= 0.0 || projected.z >= 1.0) return 1.0;
    const float texelSize = ShadowParameters.x;
    const float depth = projected.z - ShadowParameters.z;
    float visibility = 0.0;
    if (ShadowOptions.y < 0.5)
    {
        uint width, height;
        ShadowDepth.GetDimensions(width, height);
        const int2 pixel = clamp(int2(uv * float2(width, height)), int2(0, 0), int2(width, height) - 1);
        const float2 center = (float2(pixel) + 0.5) * texelSize;
        visibility = depth + dot(center - uv, gradient) <= ShadowDepth.Load(int3(pixel, 0)) ? 1.0 : 0.0;
    }
    else
    {
        // Linear comparison samples up to one texel on either side of the tap.
        const float filterBias = min(dot(abs(gradient), float2(texelSize, texelSize)), 0.003);
        [unroll] for (int y = -2; y <= 2; ++y)
            [unroll] for (int x = -2; x <= 2; ++x)
            {
                const float2 offset = float2(x, y) * texelSize * ShadowParameters.y;
                visibility += ShadowDepth.SampleCmpLevelZero(ShadowSampler, uv + offset,
                    depth + dot(offset, gradient) - filterBias);
            }
        visibility /= 25.0;
    }
    return lerp(1.0, visibility, ShadowParameters.w);
}

float3 shadowedColor(ShadowPixel input)
{
    return input.Ambient + input.Diffuse.rgb * shadowVisibility(input);
}
#endif
