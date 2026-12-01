#define main surfaceColor
#include "unlitTexturePS.hlsl"
#undef main
#define ACTOR_SHADOW_FUNCTION_ONLY
#include "actorShadowPS.hlsli"
#include "spotSurface.hlsli"

float4 main(PS_IN input, float3 world : TEXCOORD1, float3 normal : TEXCOORD2) : SV_Target
{
    float4 color = surfaceColor(input);
    color.rgb *= 1 + receivedSpotLight(world, normal);
    return shadeActorShadow(color, world);
}
