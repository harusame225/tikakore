#define main caveFloorColor
#include "caveFloorPS.hlsl"
#undef main
#include "stageDome.hlsli"
#include "playerSpot.hlsli"

Texture2D<float> ActorDepth : register(t4);
SamplerComparisonState ShadowSampler : register(s1);

Texture2D<float> SpotDepth : register(t5);
SamplerComparisonState SpotSampler : register(s2);

// Spacing in shadow-map texels. Increase for a wider, softer edge.
static const float SHADOW_SOFTNESS = 3.0;
static const float SHADOW_WEIGHTS[5] = {1, 4, 6, 4, 1};

float shadowVisibility(float4 clip, float biasFactor, Texture2D<float> depthMap, SamplerComparisonState comparison)
{
    if (clip.w <= 0) return 1;
    float3 ndc = clip.xyz / clip.w;
    if (any(abs(ndc.xy) >= 1) || ndc.z < 0 || ndc.z > 1) return 1;

    uint width, height;
    depthMap.GetDimensions(width, height);
    float2 texelSize = 1.0 / float2(width, height);
    float2 uv = ndc.xy * float2(0.5, -0.5) + 0.5;
    float receiverDepth = ndc.z - biasFactor / (clip.w * clip.w);
    float lit = 0;
    // Weighted 5x5 PCF with bilinear depth comparisons keeps the edge continuous
    // as actors, the camera and the title letters move between texels.
    [unroll] for (int y = -2; y <= 2; ++y)
    {
        [unroll] for (int x = -2; x <= 2; ++x)
        {
            float2 offset = float2(x, y) * texelSize * SHADOW_SOFTNESS;
            float weight = SHADOW_WEIGHTS[x + 2] * SHADOW_WEIGHTS[y + 2];
            lit += weight * depthMap.SampleCmpLevelZero(comparison, uv + offset, receiverDepth);
        }
    }
    return lit / 256.0;
}

float4 main(PS_IN input, float3 world : TEXCOORD1, float3 normal : TEXCOORD2) : SV_Target
{
    normal = normalize(normal);
    float sky = saturate(0.5 + 0.5 * normal.y);
    float direct = saturate(dot(normal, normalize(DomePosition - world)));
    float4 domeClip = mul(float4(world, 1), LightViewProjection);
    float3 lighting = sky * Light.Ambient.rgb + direct * Light.Diffuse.rgb
        * shadowVisibility(domeClip, DepthBiasFactor, ActorDepth, ShadowSampler);
    if (SpotIntensity > 0)
    {
        float4 clip = mul(float4(world, 1), SpotViewProjection);
        float spot = spotLighting(world, normal, clip);
        [branch] if (spot > 0)
            lighting += spot * shadowVisibility(clip, SpotDepthBias, SpotDepth, SpotSampler);
    }
    input.Diffuse.rgb *= lighting;
    return caveFloorColor(input);
}
