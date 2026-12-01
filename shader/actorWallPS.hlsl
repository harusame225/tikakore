#define main surfaceColor
#include "stageWallPS.hlsl"
#undef main
#define ACTOR_SHADOW_FUNCTION_ONLY
#include "actorShadowPS.hlsli"

float4 main(PS_IN input, float3 world : TEXCOORD1, float3 normal : TEXCOORD2) : SV_Target
{
    return shadeActorShadow(surfaceColor(input, world, normal), world);
}
