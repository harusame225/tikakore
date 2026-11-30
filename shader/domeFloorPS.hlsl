#define main caveFloorColor
#include "caveFloorPS.hlsl"
#undef main
#include "stageDome.hlsli"

Texture2D<float> ActorDepth : register(t4);

float actorVisibility(float3 world)
{
    float4 clip = mul(float4(world, 1), LightViewProjection);
    if (clip.w <= 0) return 1;
    float3 ndc = clip.xyz / clip.w;
    if (any(abs(ndc.xy) >= 1) || ndc.z < 0 || ndc.z > 1) return 1;

    uint width, height;
    ActorDepth.GetDimensions(width, height);
    int2 size = int2(width, height);
    int2 center = int2((ndc.xy * float2(0.5, -0.5) + 0.5) * size);
    float receiverDepth = ndc.z - DepthBiasFactor / (clip.w * clip.w);
    float lit = 0;
    [unroll] for (int y = -1; y <= 1; ++y)
    {
        [unroll] for (int x = -1; x <= 1; ++x)
        {
            int2 p = center + int2(x, y);
            if (any(p < 0) || any(p >= size)) lit += 1;
            else lit += step(receiverDepth, ActorDepth.Load(int3(p, 0)));
        }
    }
    return lit / 9;
}

float4 main(PS_IN input, float3 world : TEXCOORD1, float3 normal : TEXCOORD2) : SV_Target
{
    normal = normalize(normal);
    float sky = saturate(0.5 + 0.5 * normal.y);
    float direct = saturate(dot(normal, normalize(DomePosition - world)));
    input.Diffuse.rgb *= sky * Light.Ambient.rgb + direct * Light.Diffuse.rgb * actorVisibility(world);
    return caveFloorColor(input);
}
