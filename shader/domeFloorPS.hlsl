#define main caveFloorColor
#include "caveFloorPS.hlsl"
#undef main
#include "stageDome.hlsli"
#include "spotSurface.hlsli"

Texture2D<float> ActorDepth : register(t4);
SamplerComparisonState ShadowSampler : register(s1);

float4 main(PS_IN input, float3 world : TEXCOORD1, float3 normal : TEXCOORD2) : SV_Target
{
    normal = normalize(normal);
    float sky = saturate(0.5 + 0.5 * normal.y);
    float direct = saturate(dot(normal, normalize(DomePosition - world)));
    float4 domeClip = mul(float4(world, 1), LightViewProjection);
    float3 lighting = sky * Light.Ambient.rgb + direct * Light.Diffuse.rgb
        * shadowVisibility(domeClip, DepthBiasFactor, ActorDepth, ShadowSampler);
    lighting += receivedSpotLight(world, normal);
    input.Diffuse.rgb *= lighting;
    return caveFloorColor(input);
}
